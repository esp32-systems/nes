// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_machine.c
//      Purpose :   The machine : its memory, its time, and what is due when
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The time is a03.cycle, a count of the processor's cycles that goes round. The picture chip's is the master clock's : a
//      cycle is 12 of those and a dot 4, or 16 and 5 for PAL. The picture chip only runs when something looks at it or changes it, and
//      then it catches up.
//
//      A frame here is from the start of line 240, the first after the picture, to the next. The processor runs until the first
//      of these :
//
//          frameAt         The end of the frame
//          mapEventAt      The mapper's counter gets to 0
//          riseAt          Line 12 of the picture chip's address may rise for the time that makes a mapper like MMC3 interrupt
//          soundAt         The sound has waited for long enough
//
//      Interrupts aren't events : the processor is told when their line went low, even when that hasn't happened yet.
//

#include <string.h>
#include "common_module.h"
#include "apu2a03_module.h"
#include "nes_mapper.h"
#include "nes_extra.h"
#ifdef CPU_DEBUGGER
#include "a03_debugger.h"
#endif

const REGION regions[MCH_REGIONS] = {
    { "NTSC",1789773,12,4,262,241,true,297805 },
    { "PAL",1662607,16,5,312,241,false,332475 },
    { "Dendy",1773448,15,5,312,291,false,354640 }
};

#define SOUND_CYCLES    (7400)                                                      // About 4ms
#define WARM_CYCLES     (29658)                                                     // The picture chip doesn't interrupt until then
#define PASSED          A03_PASSED

static uint8_t ram[0x800];
uint8_t mchNames[0x1000];
const uint8_t *mchRead[32];
uint8_t *mchWrite[32];

static const REGION *region = &regions[REGION_NTSC];
static int wanted = MCH_AUTOMATIC;
static bool isUnlimited = false;
static int cycleTime = 12;
static uint32_t phase = 0;                                                          // Of the picture chip's time, with the processor's
static uint32_t frameAt,riseAt,soundAt;
uint32_t mapEventAt;
static uint32_t warmAt;
static bool isWarm = false;
static bool isShown = false;                                                        // This frame is to be drawn
static bool isSyncing = false,isFrameDone = false;
static uint32_t oamAt,sampleAt;                                                     // When each kind of DMA wants the processor
static uint16_t oamPage;
static bool isSoundIRQ = false,isMapperIRQ = false;
static uint32_t soundIRQ,mapperIRQ;
static int64_t clockAll = 0;                                                        // As 64 bits, at clockFrom
static uint32_t clockFrom = 0;

//
//      When in its cycle a register is read and written, in the master clock's. (Found with blargg's tests of the vertical blank.)
//
#define READ_AT         (0)
#define WRITE_AT        (ppu.dotTime)

static inline uint32_t _TimeOf(uint32_t cycle) { return cycle * cycleTime + phase; }
uint32_t KEEPINRAM(MCHNow)(void) { return _TimeOf(a03.cycle); }

uint32_t KEEPINRAM(MCHCycleOf)(uint32_t time) {
    const int32_t d = (int32_t)(time - _TimeOf(a03.cycle));
    return a03.cycle + ((d >= 0) ? (d + cycleTime - 1) / cycleTime : -(-d / cycleTime));
}

static void KEEPINRAM(_SyncTo)(uint32_t time) {
    if (isSyncing) return;                                                          // (A mapper, called by the picture chip.)
    isSyncing = true;PPURun(time);isSyncing = false;
}
void KEEPINRAM(MCHSyncPicture)(void) { _SyncTo(_TimeOf(a03.cycle)); }

int64_t KEEPINRAM(MCHClock)(void) { return clockAll + (uint32_t)(a03.cycle - clockFrom); }

// *******************************************************************************************
//
//                                          What is due
//
// *******************************************************************************************

#define IS_SHOWN()      ((ppu.mask & PPU_MASK_SHOWN) != 0)
#define HIGH_SEEN       (3)

/**
 * @brief      When line 12 will have risen as many times as the mapper is waiting for. It rises once a line : as the sprites are read if they
 *             are in the second half of the patterns, or as the background is. With tall sprites it could be at any of the 8. If it
 *             doesn't happen, this looks again.
 */
static void KEEPINRAM(_PlanRise)(void) {
    const int count = (mapper != NULL && mapper->wait != NULL && IS_SHOWN()) ? mapper->wait() : 0;
    const bool isTall = (ppu.ctrl & PPU_CTRL_TALL) != 0,isBack = (ppu.ctrl & PPU_CTRL_BACK) != 0,isSprite = (ppu.ctrl & PPU_CTRL_SPRITE) != 0;
    if (count == 0 || (!isTall && isBack == isSprite)) { riseAt = a03.cycle + A03_FAR;return; }
    //
    //      The picture chip sees one HIGH_SEEN dots after it happens, as that is when the pattern has been read. If it has stopped between
    //      the two then this one is still to come.
    //
    int dot = (isTall || isSprite) ? 262 : 326,line = ppu.line;
    if (ppu.dot >= dot + HIGH_SEEN) {
        if (isTall && ppu.dot < 326 + HIGH_SEEN && count == 1) {
            const int slot = (ppu.dot - 262 - HIGH_SEEN) / 8 + 1;
            dot = (slot < 8) ? 262 + slot * 8 : 326;
        } else line++;
    }
    //
    //      Of the times in a frame, which : one in each row, one in the line before the first, and if it is the background's, another as that
    //      line starts, as it was low since the picture ended.
    //
    const int last = ppu.lines - 1,times = PPU_ROWS + (isBack ? 2 : 1);
    int n = (line > last) ? times : (line >= PPU_ROWS) ? PPU_ROWS : line;
    if (isBack && line == last && ppu.dot >= 6 + HIGH_SEEN) n++;
    n += count - 1;
    line = n / times * ppu.lines;
    n %= times;
    if (n >= PPU_ROWS) { line += last;if (isBack && n == PPU_ROWS) dot = 6; } else line += n;
    if (line == ppu.line && ppu.dot >= dot) dot += HIGH_SEEN;
    riseAt = MCHCycleOf(PPUTimeOf(line,dot));
}

void KEEPINRAM(MCHPlan)(void) {
    _PlanRise();
    int32_t next = (int32_t)(frameAt - a03.cycle);
    const int32_t map = (int32_t)(mapEventAt - a03.cycle),rise = (int32_t)(riseAt - a03.cycle),sound = (int32_t)(soundAt - a03.cycle);
    if (map < next) next = map;
    if (rise < next) next = rise;
    if (sound < next) next = sound;
    a03.eventAt = a03.cycle + next;
    A03Refresh();
}

static void KEEPINRAM(_Sound)(void) {
    APTRun(a03.cycle);
    AUDAdvance(a03.cycle);
    soundAt = a03.cycle + SOUND_CYCLES;
}

/**
 * @brief      The picture chip's interrupt : when its flag will be set in this frame, if it is to interrupt.
 */
static void KEEPINRAM(_PlanNMI)(void) {
    const uint32_t at = MCHCycleOf(PPUTimeOf(ppu.vblankLine,1));
    a03.nmiAt = (ppu.ctrl & PPU_CTRL_NMI) ? at : a03.cycle + A03_FAR;
}

static void KEEPINRAM(_Event)(void) {
    if (PASSED(a03.cycle,mapEventAt)) mapper->event();
    if (PASSED(a03.cycle,riseAt)) MCHSyncPicture();
    if (PASSED(a03.cycle,soundAt)) _Sound();
    if (PASSED(a03.cycle,frameAt)) {
        MCHSyncPicture();
        frameAt = MCHCycleOf(PPUTimeOf(PPU_ROWS + ppu.lines,1));
        _PlanNMI();
        isFrameDone = true;
        #ifdef CPU_DEBUGGER
        DBGNewFrame();
        #endif
        A03Stop();
    }
    MCHPlan();
}

// *******************************************************************************************
//
//                                          Interrupts
//
// *******************************************************************************************

static void KEEPINRAM(_SetIRQ)(void) {
    uint32_t at = a03.cycle + A03_FAR;
    if (isSoundIRQ) at = soundIRQ;
    if (isMapperIRQ && (!isSoundIRQ || PASSED(soundIRQ,mapperIRQ))) at = mapperIRQ;
    a03.irqAt = at;
    A03Refresh();
}
void KEEPINRAM(APTSetIRQ)(uint32_t at,bool isOn) { isSoundIRQ = isOn;soundIRQ = at;_SetIRQ(); }

void KEEPINRAM(MCHMapperIRQ)(uint32_t at,bool isOn) {
    if (isOn && isMapperIRQ && PASSED(at,mapperIRQ)) return;                        // It is low already.
    if (!isOn && !isMapperIRQ) return;
    isMapperIRQ = isOn;mapperIRQ = at;_SetIRQ();
}

// *******************************************************************************************
//
//                                              DMA
//
// *******************************************************************************************

static void KEEPINRAM(_SetDMA)(void) {
    a03.dmaAt = PASSED(sampleAt,oamAt) ? oamAt : sampleAt;
    A03Refresh();
}
void KEEPINRAM(APTSetDMA)(uint32_t at,bool isOn) { sampleAt = isOn ? at : a03.cycle + A03_FAR;_SetDMA(); }
void KEEPINRAM(APTSend)(int reg,uint8_t data,uint32_t now) { AUDWrite(reg,data,now); }

static uint8_t _SlowRead(uint32_t address);
static void _SlowWrite(uint32_t address,uint8_t data);

static inline uint8_t _Read(uint32_t address) {
    const uint8_t *p = mchRead[address >> 11];
    return (p != NULL) ? p[address] : _SlowRead(address);
}

/**
 * @brief      The processor wants to read, and has to wait. Reading is on even cycles and writing on odd ones, so it may wait for one more.
 *             Until it goes on it reads the same address again and again, and a register sees that. (Not a PAL one, which was put right.)
 */
static void KEEPINRAM(_DMA)(uint32_t address) {
    const uint32_t from = a03.cycle;
    const bool isRegister = mchRead[address >> 11] == NULL && address < 0x4020 && region != &regions[REGION_PAL];
    const bool isPad = (address & 0xFFFE) == 0x4016;
    bool isOAM = PASSED(from,oamAt),isSample = PASSED(from,sampleAt),isReading = true;
    uint32_t sampleFrom = from + 2;
    int count = 0;
    uint8_t data = 0;
    const uint8_t *page = mchRead[oamPage >> 11];
    if (isOAM && !isSample && page != NULL && (int32_t)(sampleAt - from) > 520 && !isRegister) { // The usual : nothing in the way
        MCHSyncPicture();
        page += oamPage;
        if (!IS_SHOWN() || (ppu.line >= PPU_ROWS && ppu.line < ppu.lines - 2)) {
            for (int i = 0;i < 256;i++) ppu.oam[(ppu.oamAddress + i) & 0xFF] = page[i];
            for (int i = 2;i < 256;i += 4) ppu.oam[i] &= 0xE3;
            a03.bus = page[255];
            a03.cycle = from + ((from & 1) ? 513 : 514);
            oamAt = a03.cycle + A03_FAR;_SetDMA();
            return;
        }
    }
    if (isRegister) _SlowRead(address);
    a03.cycle++;
    while (isOAM || isSample) {
        const uint32_t now = a03.cycle;
        const bool isGet = !(now & 1);
        if (!isSample && PASSED(now,sampleAt)) { isSample = true;sampleFrom = now + 2; }
        if (isGet && isSample && PASSED(now,sampleFrom)) {
            a03.bus = _Read(APTSampleAddress());
            APTSampleRead(a03.bus,now);
            isSample = false;
        } else if (isGet && isOAM && isReading) { data = _Read(oamPage | count);a03.bus = data;isReading = false; }
        else if (!isGet && isOAM && !isReading) {
            MCHSyncPicture();
            PPUWrite(4,data,now);
            isReading = true;
            if (++count == 256) { isOAM = false;oamAt = now + A03_FAR; }
        } else if (isRegister && !isPad) _SlowRead(address);
        a03.cycle++;
    }
    if (PASSED(a03.cycle,oamAt)) oamAt = a03.cycle + A03_FAR;
    _SetDMA();
}

// *******************************************************************************************
//
//                                    What isn't plain memory
//
// *******************************************************************************************

static uint8_t KEEPINRAM(_ReadPicture)(int reg) {
    _SyncTo(_TimeOf(a03.cycle) + READ_AT);
    uint8_t data = PPURead(reg,_TimeOf(a03.cycle));
    if (reg == 7) {                                                                 // Two together : the second is too soon for its buffer
        static uint32_t last = 0;
        static uint8_t lastData;
        if (a03.cycle - last == 1) data = lastData;
        last = a03.cycle;lastData = data;
    }
    if (reg == 2 && ppu.line == ppu.vblankLine && ppu.dot >= 1 && ppu.dot <= 3) a03.nmiAt = a03.cycle + A03_FAR; // Its flag is read as it is set
    if (reg == 2) A03Refresh();
    return data;
}

static uint8_t KEEPINRAM(_SlowRead)(uint32_t address) {
    if (address < 0x4000) return _ReadPicture(address & 7);
    if (address < 0x4020) {
        if (address == 0x4015) { APTRun(a03.cycle);return (APTRead(a03.cycle) & 0xDF) | (a03.bus & 0x20); }
        if (address == 0x4016 || address == 0x4017) return (a03.bus & (cartridge.isArcade ? 0x80 : 0xE0)) | PADRead(address & 1,a03.cycle);
        return a03.bus;
    }
    const int data = (mapper != NULL && mapper->readLow != NULL && address < 0x8000) ? mapper->readLow(address) : -1;
    return (data < 0) ? a03.bus : data;
}

//
//      A real one ignores $2000, $2001, $2005 and $2006 for its first frame. Some games enable the interrupt then and aren't ready for it, so
//      $2000 is. The others aren't, as a Famicom game by Namco checks its cartridge then, and stops if $2006 doesn't work.
//
static void KEEPINRAM(_WritePicture)(int reg,uint8_t data) {
    if (!isWarm && reg == 0) {
        if (!PASSED(a03.cycle,warmAt)) return;
        isWarm = true;
    }
    const uint32_t time = _TimeOf(a03.cycle) + WRITE_AT;
    if (reg == 1) { _SyncTo(time);if (ppu.line < PPU_ROWS) _SyncTo(time + 2 * ppu.dotTime); } // In the picture it takes a little longer
    else if (reg == 6 && ppu.isSecond) _SyncTo(time + 3 * ppu.dotTime);             // and this for the address to be used.
    else _SyncTo(time);
    const uint8_t was = ppu.ctrl;
    PPUWrite(reg,data,_TimeOf(a03.cycle));
    if (reg == 0) {
        if (((was ^ data) & PPU_CTRL_NMI) != 0) {
            if (!(data & PPU_CTRL_NMI)) { if (!PASSED(a03.cycle,a03.nmiAt + 1)) a03.nmiAt = a03.cycle + A03_FAR; }
            else if (ppu.vblank) a03.nmiAt = a03.cycle;                             // The flag is set already
            else if (ppu.line >= PPU_ROWS && ppu.line <= ppu.vblankLine && !(ppu.line == ppu.vblankLine && ppu.dot > 1)) _PlanNMI();
        }
        MCHPlan();
    } else if (reg == 1) MCHPlan();
}

static void KEEPINRAM(_SlowWrite)(uint32_t address,uint8_t data) {
    if (address >= 0x8000) { if (mapper->write != NULL) mapper->write(address,data);return; }
    if (address < 0x4000) { _WritePicture(address & 7,data);return; }
    if (address < 0x4020) {
        if (address == 0x4014) { oamPage = data << 8;oamAt = a03.cycle + 1;_SetDMA(); }
        else if (address == 0x4016) { PADWrite(data);if (cartridge.isArcade) ARCWrite(data); }
        else if (address < 0x4018) APTWrite(address & 0x1F,data,a03.cycle);
        return;
    }
    if (mapper->writeLow != NULL) mapper->writeLow(address,data);
}

#define A03_RAM                 ram
#define A03_PAGE_READ(a)        mchRead[(a) >> 11]
#define A03_PAGE_WRITE(a)       mchWrite[(a) >> 11]
#define A03_SLOW_READ(a)        _SlowRead(a)
#define A03_SLOW_WRITE(a,d)     _SlowWrite(a,d)
#define A03_DMA(a)              _DMA(a)
#define A03_EVENT()             _Event()
#include "a03_execute.h"

// *******************************************************************************************
//
//                                         The picture's lines
//
// *******************************************************************************************

void KEEPINRAM(PPUShowLine)(int line) {
    if (PADIsGunUsed()) PADSeeLine(line);
    if (!isShown) return;
    MCHLINE *l = VIDNextLine();
    l->row = line;
    PADCross(&l->crossX,&l->crossY);
    if (l->crossX < 0 || line < l->crossY - 5 || line > l->crossY + 5) l->crossX = l->crossY = -1;  // (So that only those rows are drawn again.)
    l->isWide = ppu.isWide;
    if (ppu.isWide) memcpy(l->wide,ppu.wide,sizeof(l->wide));
    else { memcpy(l->pixels,ppu.pixels,MCH_WIDTH);memcpy(l->colours,ppu.colours,sizeof(l->colours)); }
    VIDLine();
}

// *******************************************************************************************
//
//                                            Running it
//
// *******************************************************************************************

const REGION *MCHRegion(void) { return region; }
int MCHGetRegion(void) { return wanted; }
int MCHFrameTime(void) { return (int)((int64_t)region->frameCycles10 * 100000 / region->clock); }
int MCHGetUnlimited(void) { return isUnlimited; }
void MCHSetUnlimited(int on) { isUnlimited = on != 0;ppu.isUnlimited = isUnlimited; }

static void _UseRegion(void) {
    region = &regions[(wanted != MCH_AUTOMATIC) ? wanted : cartridge.isIn ? cartridge.region : REGION_NTSC];
    cycleTime = region->cycleTime;
    ppu.dotTime = region->dotTime;ppu.lines = region->lines;ppu.vblankLine = region->vblankLine;ppu.skips = region->skips;
    ppu.isPAL = region == &regions[REGION_PAL];
    phase = 0;
}
void MCHSetRegion(int n) { if (n != wanted) { wanted = n;if (cartridge.isIn) MCHPower(); } }

/**
 * @brief      Times that are far away mustn't be got to. (It would take 10 minutes.)
 */
static void KEEPINRAM(_KeepFar)(uint32_t *at) { if ((int32_t)(*at - a03.cycle) > 0x30000000) *at = a03.cycle + A03_FAR; }

#ifdef CPU_DEBUGGER
/**
 * @brief      The debugger's lines about the picture chip and the mapper (names and values, with tabs between), and its other memory : page 0 is the picture chip's, 1 the sprites, and
 *             then the cartridge's program, 8K each.
 */
static void _Lines(int n,char *buffer) {
    if (n == 0) sprintf(buffer,"LN\t%d\tDT\t%d",ppu.line,ppu.dot);
    if (n == 1) sprintf(buffer,"V\t%04X",(unsigned)ppu.v);
    if (n == 2) sprintf(buffer,"T\t%04X",(unsigned)ppu.t);
    if (n == 3) sprintf(buffer,"CM\t%02X %02X",ppu.ctrl,ppu.mask);                   // $2000 and $2001
    if (n >= 4) MAPLines(n - 4,buffer);
}
static uint8_t _Page(int page,uint16_t offset) {
    if (page == 0) return PPUPeek(offset);
    if (page == 1) return ppu.oam[offset & 0xFF];
    return cartridge.prg[((page - 2) * 0x2000 + (offset & 0x1FFF)) % cartridge.prgSize];
}
#endif

static void _Start(bool isPower) {
    const bool isPAL = region == &regions[REGION_PAL];
    clockAll = MCHClock();
    if (isPower && (a03.cycle & 1)) a03.cycle++;
    clockFrom = a03.cycle;
    oamAt = sampleAt = a03.cycle + A03_FAR;
    a03.nmiAt = a03.irqAt = a03.dmaAt = a03.eventAt = a03.cycle + A03_FAR;
    isSoundIRQ = isMapperIRQ = false;
    if (isPower) {
        memset(ram,0,sizeof(ram));memset(mchNames,0,sizeof(mchNames));
        for (int i = 0;i < 32;i++) { mchRead[i] = NULL;mchWrite[i] = NULL; }
        for (int i = 0;i < 4;i++) mchRead[i] = mchWrite[i] = MCHBias(ram,i * 0x800);
        PPUPower();
        ppu.at = _TimeOf(a03.cycle);
        ppu.isUnlimited = isUnlimited;
    } else PPUReset();
    AUDReset(isPower,a03.cycle);
    APTReset(isPower,isPAL,a03.cycle);
    if (isPower) MAPReset();                                                        // (The reset button isn't connected to most of them.)
    PADReset();
    isWarm = false;warmAt = a03.cycle + WARM_CYCLES;
    if (isPower) { ARCReset();VIDMakeColours(); }
    if (ppu.line >= PPU_ROWS) frameAt = MCHCycleOf(PPUTimeOf(PPU_ROWS + ppu.lines,1)); else frameAt = MCHCycleOf(PPUTimeOf(PPU_ROWS,1));
    soundAt = a03.cycle + SOUND_CYCLES;
    riseAt = a03.cycle + A03_FAR;
    A03Reset(isPower);
    MCHPlan();
    #ifdef CPU_DEBUGGER
    DBGSetPages(_Page,2 + cartridge.prgSize / 0x2000,0);
    if (isPower) DBGNewFrame();
    DBGAfterReset();
    #endif
}

void MCHPower(void) { _UseRegion();_Start(true); }
void MCHReset(void) { _Start(false); }

bool MCHInitialise(void) {
    if (!CARInitialise() || !VIDInitialise()) return false;
    mapEventAt = A03_FAR;
    #ifdef CPU_DEBUGGER
    DBGSetMachine(MCHPeek,_Lines,MCHReset);
    #endif
    MCHPower();
    return true;
}

void KEEPINRAM(MCHRunFrame)(bool draw) {
    isShown = draw;ppu.isDrawn = draw || PADIsGunUsed();
    PADUpdate();
    if (cartridge.isIn) {
        isFrameDone = false;
        #ifdef CPU_DEBUGGER
        while (!isFrameDone && DBGExecute()) { }
        #else
        while (!isFrameDone) A03Execute();
        #endif
    } else for (int i = 0;i < MCH_ROWS && draw;i++) {                               // Nothing : grey
        MCHLINE *l = VIDNextLine();
        memset(l,0,sizeof(MCHLINE));l->row = i;l->crossX = l->crossY = -1;VIDLine();
    }
    MCHGetStatistics()->cycles = MCHClock();
    clockAll = MCHClock();clockFrom = a03.cycle;
    _KeepFar(&a03.nmiAt);_KeepFar(&a03.irqAt);_KeepFar(&oamAt);_KeepFar(&sampleAt);_KeepFar(&mapEventAt);_KeepFar(&riseAt);
    _SetDMA();
    CARUpdate();
}

uint8_t MCHPeek(uint16_t address) {
    const uint8_t *p = mchRead[address >> 11];
    if (p != NULL) return p[address];
    if (address == 0x4015) return APTPeek(a03.cycle);
    if (address >= 0x2000 && address < 0x4000 && (address & 7) == 2) return (ppu.vblank ? 0x80 : 0) | (ppu.hit ? 0x40 : 0) | (ppu.overflow ? 0x20 : 0);
    return 0;
}

/**
 * @brief      control.py and the debugger : ROM can be changed as well.
 */
void MCHPoke(uint16_t address,uint8_t data) {
    uint8_t *p = (uint8_t *)mchRead[address >> 11];
    if (p != NULL) p[address] = data;
}
