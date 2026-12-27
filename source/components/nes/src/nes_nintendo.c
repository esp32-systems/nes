// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_nintendo.c
//      Purpose :   Nintendo's mappers, and those that are like MMC3
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      MMC3's counter goes down when the picture chip's address line 12 rises, if it was low for a while before that. With the background
//      in the first pattern table and the sprites in the second, that is once a line, as it starts to read the sprites. The time of
//      it is exact ; the processor is only stopped for it when the counter could get to 0, which MMC3Wait() says.
//

#include <string.h>
#include "nes_mapper.h"

// *******************************************************************************************
//
//                              Those with no more than a register
//
// *******************************************************************************************

static uint8_t _Conflict(uint16_t address,uint8_t data) { return data & mchRead[address >> 11][address]; } // The ROM is on the bus as well

static void _WriteUxROM(uint16_t address,uint8_t data) { MAPPrg16(0,(cartridge.submapper == 2) ? _Conflict(address,data) : data); }
static void _WriteCNROM(uint16_t address,uint8_t data) { MAPChr8((cartridge.submapper == 1) ? data : _Conflict(address,data)); }

static void _WriteAxROM(uint16_t address,uint8_t data) {
    if (cartridge.submapper == 2) data = _Conflict(address,data);
    MAPPrg32(data & 15);MAPMirror((data & 0x10) ? MIRROR_HIGH : MIRROR_LOW);
}
static void _ResetAxROM(void) { MAPPrg32(0);MAPMirror(MIRROR_LOW); }

static void _WriteCPROM(uint16_t address,uint8_t data) { MAPChr4(1,data & 3); }
static void _ResetCPROM(void) { MAPPrg32(0);MAPChr4(0,0);MAPChr4(1,0); }

static void _WriteGxROM(uint16_t address,uint8_t data) { MAPPrg32((data >> 4) & 3);MAPChr8(data & 3); }
static void _Reset32(void) { MAPPrg32(0); }

//
//      34 is two boards : BNROM has RAM for its patterns, and NINA-001 a ROM, with registers at the end of its RAM.
//      Changed games use both, so neither excludes the other.
//
static void _WriteBNROM(uint16_t address,uint8_t data) { if (cartridge.submapper != 1) MAPPrg32(data); }
static void _WriteNINA(uint16_t address,uint8_t data) {
    if (address < 0x6000) return;
    if (cartridge.wramSize > 0) cartridge.wram[address & 0x1FFF] = data;
    if (address == 0x7FFD) MAPPrg32(data & 1);
    if (address == 0x7FFE) MAPChr4(0,data & 15);
    if (address == 0x7FFF) MAPChr4(1,data & 15);
}
static void _ResetBNROM(void) { MAPPrg32(0);if (!cartridge.isChrRAM) MAPLowRAM(0,false); }

// *******************************************************************************************
//
//                                             MMC1
//
// *******************************************************************************************

//
//      A register is written a bit at a time. A second write in the cycle after another, as INC does, is ignored (Bill & Ted).
//
static struct { uint8_t shifter,count,control,chr[2],prg;uint32_t last; } mmc1;

static void _MapMMC1(void) {
    static const uint8_t mirrors[4] = { MIRROR_LOW,MIRROR_HIGH,MIRROR_VERTICAL,MIRROR_HORIZONTAL };
    const int outer = (cartridge.prgSize > 0x40000) ? (mmc1.chr[0] & 0x10) : 0,prg = (mmc1.prg & 15) | outer; // SUROM : another 256K
    MAPMirror(mirrors[mmc1.control & 3]);
    if (!(mmc1.control & 0x08)) MAPPrg32(prg >> 1);
    else if (mmc1.control & 0x04) { MAPPrg16(0,prg);MAPPrg16(1,15 | outer); }
    else { MAPPrg16(0,outer);MAPPrg16(1,prg); }
    if (mmc1.control & 0x10) { MAPChr4(0,mmc1.chr[0]);MAPChr4(1,mmc1.chr[1]); } else MAPChr8(mmc1.chr[0] >> 1);
    if (cartridge.wramSize > 0x4000) MAPLowRAM((mmc1.chr[0] >> 2) & 3,true);        // SXROM's 32K, or SOROM's 16K
    else if (cartridge.wramSize > 0x2000) MAPLowRAM((mmc1.chr[0] >> 3) & 1,true);
}

static void _WriteMMC1(uint16_t address,uint8_t data) {
    const uint32_t since = a03.cycle - mmc1.last;
    mmc1.last = a03.cycle;
    if (since == 1) return;
    if (data & 0x80) { mmc1.count = mmc1.shifter = 0;mmc1.control |= 0x0C;_MapMMC1();return; }
    mmc1.shifter |= (data & 1) << mmc1.count;
    if (++mmc1.count < 5) return;
    switch ((address >> 13) & 3) {
        case 0: mmc1.control = mmc1.shifter;break;
        case 1: mmc1.chr[0] = mmc1.shifter;break;
        case 2: mmc1.chr[1] = mmc1.shifter;break;
        case 3: mmc1.prg = mmc1.shifter;break;
    }
    mmc1.count = mmc1.shifter = 0;
    if (cartridge.mapper == 155 || cartridge.submapper != 5) _MapMMC1();
}

static void _ResetMMC1(void) { memset(&mmc1,0,sizeof(mmc1));mmc1.control = 0x0C;_MapMMC1();if (cartridge.submapper == 5) MAPPrg32(0); }

//
//      The Nintendo World Championships : MMC1, with half of its ROM chosen by the first register, and a timer that ends the game
//
static CYCLES contest;
static bool isContestOpen;

static void _WriteContest(uint16_t address,uint8_t data) {
    const uint8_t was = mmc1.chr[0];
    _WriteMMC1(address,data);
    const uint8_t now = mmc1.chr[0];
    if (!isContestOpen && (was & 0x10) && !(now & 0x10)) isContestOpen = true;
    MAPChr8(0);
    if (!isContestOpen) MAPPrg32(0);
    else if (!(now & 0x08)) MAPPrg32((now >> 1) & 3);
    else {
        const int prg = 8 | (mmc1.prg & 7);
        if (!(mmc1.control & 0x08)) MAPPrg32(prg >> 1);
        else if (mmc1.control & 0x04) { MAPPrg16(0,prg);MAPPrg16(1,15); } else { MAPPrg16(0,8);MAPPrg16(1,prg); }
    }
    if (now & 0x10) { MCHMapperIRQ(0,false);CYCSet(&contest,0x28000000,false); }
    else if (!contest.isOn && isContestOpen) CYCSet(&contest,0x28000000,true);
}
static void _ContestOver(void) { MCHMapperIRQ(mapEventAt,true);CYCSet(&contest,0,false); }
static void _ResetContest(void) { memset(&mmc1,0,sizeof(mmc1));mmc1.control = 0x0C;isContestOpen = false;MAPPrg32(0);MAPChr8(0);CYCSet(&contest,0,false); }

// *******************************************************************************************
//
//                                         MMC2 and MMC4
//
// *******************************************************************************************

//
//      Two tiles, $FD and $FE, change the pattern bank when they are read (Punch-Out!!).
//
static struct { uint8_t chr[4],latch[2]; } mmc2;

static void _MapMMC2(void) { MAPChr4(0,mmc2.chr[mmc2.latch[0]]);MAPChr4(1,mmc2.chr[2 + mmc2.latch[1]]); }

static void KEEPINRAM(_FetchedMMC2)(uint32_t address) {
    const uint32_t tile = address & 0xFF0;
    if (tile != 0xFD0 && tile != 0xFE0) return;
    const int side = (address >> 12) & 1;
    if (side == 0 && cartridge.mapper == 9 && (address & 7) != 0) return;           // MMC2 : only the first row, on the left
    const uint8_t now = (tile == 0xFE0) ? 1 : 0;
    if (mmc2.latch[side] == now) return;
    mmc2.latch[side] = now;
    MAPChr4(side,mmc2.chr[side * 2 + now]);
}

static void _WriteMMC2(uint16_t address,uint8_t data) {
    switch (address >> 12) {
        case 0xA: if (cartridge.mapper == 9) MAPPrg8(0,data & 15); else MAPPrg16(0,data & 15);break;
        case 0xB: case 0xC: case 0xD: case 0xE: mmc2.chr[(address >> 12) - 0xB] = data & 0x1F;_MapMMC2();break;
        case 0xF: MAPMirror((data & 1) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);break;
    }
}

static void _ResetMMC2(void) {
    memset(&mmc2,0,sizeof(mmc2));mmc2.latch[0] = mmc2.latch[1] = 1;
    if (cartridge.mapper == 9) for (int i = 1;i < 4;i++) MAPPrg8(i,i - 4);
    _MapMMC2();
    ppu.fetched = _FetchedMMC2;
}

// *******************************************************************************************
//
//                                             MMC3
//
// *******************************************************************************************

struct MMC3 mmc3;
static uint32_t lastHigh;                                                           // When line 12 was last high

#define LOW_DOTS        (10)                                                        // How long it must have been low for

int KEEPINRAM(MMC3Prg)(int slot) {
    if (slot == 3) return -1;
    if (slot == 1) return mmc3.banks[7];
    return ((slot == 0) == !(mmc3.select & 0x40)) ? mmc3.banks[6] : -2;
}

int KEEPINRAM(MMC3Chr)(int slot) {
    if (mmc3.select & 0x80) slot ^= 4;
    return (slot < 4) ? (mmc3.banks[slot >> 1] & 0xFE) | (slot & 1) : mmc3.banks[slot - 2];
}

void KEEPINRAM(MMC3Map)(void) {
    for (int i = 0;i < 4;i++) MAPPrg8(i,(MMC3Prg(i) & mmc3.prgAnd) | mmc3.prgOr);
    for (int i = 0;i < 8;i++) MAPChr1(i,(MMC3Chr(i) & mmc3.chrAnd) | mmc3.chrOr);
}

int KEEPINRAM(MMC3Wait)(void) {
    if (!mmc3.isEnabled) return 0;
    return (mmc3.isReloading || mmc3.counter == 0) ? mmc3.latch + 1 : mmc3.counter;
}

static void KEEPINRAM(_CountMMC3)(uint32_t time) {
    const uint8_t was = mmc3.counter;
    const bool wasReloading = mmc3.isReloading;
    if (was == 0 || wasReloading) { mmc3.counter = mmc3.latch;mmc3.isReloading = false; } else mmc3.counter--;
    if (mmc3.counter == 0 && mmc3.isEnabled && (!mmc3.isOld || was != 0 || wasReloading)) MCHMapperIRQ(MCHCycleOf(time) + mmc3.delay,true);
}

static void KEEPINRAM(_HighMMC3)(uint32_t from,uint32_t to) {
    if ((int32_t)(from - lastHigh) >= LOW_DOTS * ppu.dotTime) _CountMMC3(from);
    lastHigh = to;
}

void KEEPINRAM(MMC3Write)(uint16_t address,uint8_t data) {
    switch (address & 0xE001) {
        case 0x8000: mmc3.select = data;mmc3.map();break;
        case 0x8001: mmc3.banks[mmc3.select & 7] = data;mmc3.map();break;
        case 0xA000: MAPMirror((data & 1) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);break;
        case 0xC000: MCHSyncPicture();mmc3.latch = data;MCHPlan();break;
        case 0xC001: MCHSyncPicture();mmc3.isReloading = true;mmc3.counter = 0;MCHPlan();break;
        case 0xE000: MCHSyncPicture();mmc3.isEnabled = false;MCHMapperIRQ(0,false);MCHPlan();break;
        case 0xE001: MCHSyncPicture();mmc3.isEnabled = true;MCHPlan();break;
    }
}

void MMC3Watch(void) { lastHigh = ppu.at - 100 * ppu.dotTime;ppu.high = _HighMMC3; }

void MMC3Reset(void) {
    static const uint8_t first[8] = { 0,2,4,5,6,7,0,1 };
    memset(&mmc3,0,sizeof(mmc3));
    memcpy(mmc3.banks,first,8);
    mmc3.prgAnd = mmc3.chrAnd = -1;mmc3.map = MMC3Map;
    mmc3.isOld = cartridge.submapper == 4;
    MMC3Watch();
    MMC3Map();
}

//
//      118 : bank bit 7 is which 1K the name table has
//
static void _Map118(void) {
    MMC3Map();
    for (int i = 0;i < 4;i++) MAPNames(i,MMC3Chr(i) >> 7);                          // (Always the first four 1K)
}
static void _Write118(uint16_t address,uint8_t data) { if ((address & 0xE001) != 0xA000) MMC3Write(address,data); }
static void _Reset118(void) { MMC3Reset();mmc3.map = _Map118;_Map118(); }

//
//      119 : bank bit 6 chooses its RAM. 74, 192, 194 and 195 have a few banks that are
//
static void _MapBoth(void) {
    for (int i = 0;i < 4;i++) MAPPrg8(i,MMC3Prg(i));
    for (int i = 0;i < 8;i++) {
        const int bank = MMC3Chr(i),n = cartridge.mapper;
        const bool isRAM = (n == 119) ? (bank & 0x40) != 0 : (n == 74) ? (bank & 0xFE) == 8 : (n == 192) ? (bank & 0xFC) == 8 :
                           (n == 194) ? bank < 2 : (n == 195) ? bank < 4 : (bank & 0x80) != 0;
        if (isRAM) MAPChrRAM1(i,bank & 0x3F); else MAPChr1(i,(n == 119) ? bank & 0x3F : bank);
    }
}
static void _ResetBoth(void) { MMC3Reset();mmc3.map = _MapBoth;_MapBoth(); }

//
//      Several games in one : an outer bank, written where the RAM would be
//
static void _Write47(uint16_t address,uint8_t data) {
    if (address < 0x6000) return;
    mmc3.prgAnd = 0x0F;mmc3.prgOr = (data & 1) << 4;mmc3.chrAnd = 0x7F;mmc3.chrOr = (data & 1) << 7;MMC3Map();
}
static void _Write37(uint16_t address,uint8_t data) {
    if (address < 0x6000) return;
    const int block = data & 7;
    mmc3.prgAnd = (block == 3 || block == 7) ? 7 : (block < 4) ? 7 : 15;
    mmc3.prgOr = (block < 3) ? 0 : (block == 3) ? 8 : (block < 7) ? 16 : 24;
    mmc3.chrAnd = 0x7F;mmc3.chrOr = (block & 4) << 5;MMC3Map();
}
static void _ResetOuter(void) { MMC3Reset();MAPLowNone();mapper->writeLow(0x6000,0); }

static uint8_t outer[4];
static bool isLocked;
static void _Write52(uint16_t address,uint8_t data) {
    if (address < 0x6000 || isLocked) return;
    isLocked = (data & 0x80) != 0;
    mmc3.prgAnd = (data & 0x08) ? 0x0F : 0x1F;mmc3.prgOr = ((data & 6) << 4) | ((data & 0x08) ? (data & 1) << 4 : 0);
    mmc3.chrAnd = (data & 0x40) ? 0x7F : 0xFF;mmc3.chrOr = ((data & 0x20) << 4) | ((data & 0x04) << 6) | ((data & 0x40) ? (data & 0x10) << 3 : 0);
    MMC3Map();
    if (isLocked) MAPLowRAM(0,true);
}
static void _Reset52(void) { isLocked = false;_ResetOuter(); }

static int next45;
static void _Write45(uint16_t address,uint8_t data) {                               // Four registers, one after another
    if (address < 0x6000 || isLocked) return;
    outer[next45] = data;next45 = (next45 + 1) & 3;
    isLocked = (outer[3] & 0x40) != 0;
    mmc3.prgAnd = ~outer[3] & 0x3F;mmc3.prgOr = outer[1];
    mmc3.chrAnd = (outer[2] & 8) ? 0xFF >> (~outer[2] & 7) : (outer[2] == 0) ? 0xFF : 0;
    mmc3.chrOr = outer[0] | ((outer[2] & 0xF0) << 4);
    MMC3Map();
}
static void _Reset45(void) { MMC3Reset();memset(outer,0,4);isLocked = false;next45 = 0;mmc3.prgAnd = 0x3F;MAPLowNone();MMC3Map(); }

static uint8_t override49;
static void _Map49(void) { if (override49 & 1) MMC3Map(); else { MMC3Map();MAPPrg32((override49 >> 4) & 3); } }
static void _Write49(uint16_t address,uint8_t data) {
    if (address < 0x6000) return;
    override49 = data;
    mmc3.prgAnd = 0x0F;mmc3.prgOr = (data & 0xC0) >> 2;mmc3.chrAnd = 0x7F;mmc3.chrOr = (data & 0xC0) << 1;_Map49();
}
static void _Reset49(void) { MMC3Reset();mmc3.map = _Map49;MAPLowNone();_Write49(0x6000,0); }

static void _Write44(uint16_t address,uint8_t data) {
    if ((address & 0xE001) == 0xA001) {
        const int block = (data & 7) > 6 ? 6 : data & 7;
        mmc3.prgAnd = (block == 6) ? 0x1F : 0x0F;mmc3.prgOr = block << 4;
        mmc3.chrAnd = (block == 6) ? 0xFF : 0x7F;mmc3.chrOr = block << 7;MMC3Map();
    } else MMC3Write(address,data);
}
static void _Reset44(void) { MMC3Reset();_Write44(0xA001,0); }

//
//      114, 115, 182, 187 : a register that puts 16K or 32K in place of what MMC3 wants. 114 and 182 have their registers in another order
//
static uint8_t replaced,outerChr;
static void _MapReplaced(void) {
    for (int i = 0;i < 8;i++) {
        const int half = (cartridge.mapper == 187) ? (((i ^ 4) & 4) ? 0 : (cartridge.chrSize > 0x40000) ? 0x100 : 0) : (outerChr & 1) << 8;
        MAPChr1(i,MMC3Chr(i) | half);
    }
    if (!(replaced & 0x80)) { for (int i = 0;i < 4;i++) MAPPrg8(i,MMC3Prg(i));return; }
    if (cartridge.mapper == 187) {
        const int bank = (replaced >> 1) & 15;
        if (replaced & 0x20) MAPPrg32(bank >> 1); else { MAPPrg16(0,bank);MAPPrg16(1,bank); }
    } else {
        const int bank = replaced & 15;
        if (replaced & 0x20) MAPPrg32(bank >> 1); else { MAPPrg16(0,bank);MAPPrg16(1,bank); }
    }
}
static void _WriteReplaced(uint16_t address,uint8_t data) {
    if (cartridge.mapper == 187) { if ((address & 0xF001) == 0x5000) { replaced = data;_MapReplaced(); }return; }
    if (address < 0x6000) return;
    if (address & 1) outerChr = data; else replaced = data;
    _MapReplaced();
}
static int _Read187(uint16_t address) { return (address >= 0x5000 && address < 0x6000) ? 0x80 : -1; }
static void _Write114(uint16_t address,uint8_t data) {
    static const uint8_t index[8] = { 0,3,1,5,6,7,2,4 };
    switch (address & 0xE001) {
        case 0x8000: break;
        case 0x8001: MMC3Write(0xA000,data);break;
        case 0xA000: MMC3Write(0x8000,(data & 0xC0) | index[data & 7]);break;
        case 0xA001: MMC3Write(0xC000,data);break;
        case 0xC000: MMC3Write(0x8001,data);break;
        default: MMC3Write(address,data);break;
    }
}
static void _ResetReplaced(void) {
    MMC3Reset();replaced = outerChr = 0;mmc3.map = _MapReplaced;mmc3.isOld = cartridge.mapper != 115 && cartridge.mapper != 187;
    MAPLowNone();_MapReplaced();
}

//      189 : its own board has bits 4 and 5 of what is written below $6000. Copies have the low ones of what is written above it.
static void _Map189(void) { for (int i = 0;i < 8;i++) MAPChr1(i,MMC3Chr(i));MAPPrg32(replaced); }
static void _Write189(uint16_t address,uint8_t data) {
    if (address < 0x4120 || (address & 0xF100) == 0x5000) return;                   // ($5000 is something else, in Street Fighter IV)
    if (cartridge.submapper == 1) replaced = (data & 1) | ((data & 0x10) >> 3);     // (And has bits 0 and 4.)
    else replaced = (data >> 4) | ((address >= 0x6000) ? data & 15 : 0);
    _Map189();
}
static void _Reset189(void) { MMC3Reset();replaced = 0;mmc3.map = _Map189;MAPLowNone();_Map189(); }

static void _Write250(uint16_t address,uint8_t data) { MMC3Write((address & 0xE000) | ((address >> 10) & 1),address); }

static void _Write205(uint16_t address,uint8_t data) {
    static const uint8_t prgAnds[4] = { 0x1F,0x1F,0x0F,0x0F },chrAnds[4] = { 0xFF,0xFF,0x7F,0x7F };
    if (address < 0x6000) return;
    mmc3.prgAnd = prgAnds[data & 3];mmc3.prgOr = (data & 3) << 4;mmc3.chrAnd = chrAnds[data & 3];mmc3.chrOr = (data & 3) << 7;MMC3Map();
}

//
//      165 : MMC3 with MMC2's two tiles (Fire Emblem), where bank 0 is RAM
//
static uint8_t latch165[2];
static void _Map165(void) {
    for (int i = 0;i < 4;i++) MAPPrg8(i,MMC3Prg(i));
    static const uint8_t which[2][2] = { { 0,1 },{ 2,4 } };
    for (int side = 0;side < 2;side++) {
        const int bank = mmc3.banks[which[side][latch165[side]]];
        for (int i = 0;i < 4;i++) if (bank == 0) MAPChrRAM1(side * 4 + i,i); else MAPChr1(side * 4 + i,(bank & 0xFC) + i);
    }
}
static void _Fetched165(uint32_t address) {
    const uint32_t tile = address & 0xFF0;
    if (tile != 0xFD0 && tile != 0xFE0) return;
    const int side = (address >> 12) & 1;
    if (latch165[side] != (tile == 0xFE0)) { latch165[side] = tile == 0xFE0;_Map165(); }
}
static void _Reset165(void) { MMC3Reset();latch165[0] = latch165[1] = 0;mmc3.map = _Map165;ppu.fetched = _Fetched165;_Map165(); }

//
//      The one before MMC3 (Namco 108) : no counter, nor choice of name tables. 88 and 154 have more patterns, 95 and 154 the name tables' bit
//
static void _Map206(void) {
    for (int i = 0;i < 4;i++) MAPPrg8(i,MMC3Prg(i));
    for (int i = 0;i < 8;i++) {
        const int bank = MMC3Chr(i) & 0x3F;
        MAPChr1(i,(cartridge.mapper == 88 || cartridge.mapper == 154) ? bank | ((i & 4) << 4) : bank);
    }
    if (cartridge.mapper == 76) for (int i = 0;i < 4;i++) MAPChr2(i,mmc3.banks[2 + i] & 0x3F);
    if (cartridge.mapper == 95) for (int i = 0;i < 4;i++) MAPNames(i,(mmc3.banks[i >> 1] >> 5) & 1);
}
static void _Write206(uint16_t address,uint8_t data) {
    if (cartridge.mapper == 154) MAPMirror((data & 0x40) ? MIRROR_HIGH : MIRROR_LOW);
    if (address < 0xA000) MMC3Write(address,(address & 1) ? data : data & 7);
}
static void _Reset206(void) { MMC3Reset();mmc3.map = _Map206;ppu.high = NULL;_Map206(); }

const MAPPER mappersNintendo[] = {
    { 0,"NROM",NULL,NULL,NULL,NULL,NULL,NULL },
    { 1,"MMC1",_ResetMMC1,_WriteMMC1,NULL,NULL,NULL,NULL },
    { 2,"UxROM",NULL,_WriteUxROM,NULL,NULL,NULL,NULL },
    { 3,"CNROM",NULL,_WriteCNROM,NULL,NULL,NULL,NULL },
    { 4,"MMC3",MMC3Reset,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 7,"AxROM",_ResetAxROM,_WriteAxROM,NULL,NULL,NULL,NULL },
    { 9,"MMC2",_ResetMMC2,_WriteMMC2,NULL,NULL,NULL,NULL },
    { 10,"MMC4",_ResetMMC2,_WriteMMC2,NULL,NULL,NULL,NULL },
    { 13,"CPROM",_ResetCPROM,_WriteCPROM,NULL,NULL,NULL,NULL },
    { 34,"BNROM, NINA-001",_ResetBNROM,_WriteBNROM,_WriteNINA,NULL,NULL,NULL },
    { 37,"MMC3, 3 games",_ResetOuter,MMC3Write,_Write37,NULL,NULL,MMC3Wait },
    { 44,"MMC3, 7 games",_Reset44,_Write44,NULL,NULL,NULL,MMC3Wait },
    { 45,"MMC3, many games",_Reset45,MMC3Write,_Write45,NULL,NULL,MMC3Wait },
    { 47,"MMC3, 2 games",_ResetOuter,MMC3Write,_Write47,NULL,NULL,MMC3Wait },
    { 49,"MMC3, 4 games",_Reset49,MMC3Write,_Write49,NULL,NULL,MMC3Wait },
    { 52,"MMC3, 7 games",_Reset52,MMC3Write,_Write52,NULL,NULL,MMC3Wait },
    { 66,"GxROM",_Reset32,_WriteGxROM,NULL,NULL,NULL,NULL },
    { 74,"MMC3, 2K of RAM",_ResetBoth,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 76,"Namco 3446",_Reset206,_Write206,NULL,ARCRead206,NULL,NULL },
    { 88,"Namco 3433",_Reset206,_Write206,NULL,ARCRead206,NULL,NULL },
    { 95,"Namco 3425",_Reset206,_Write206,NULL,ARCRead206,NULL,NULL },
    { 105,"World Championships",_ResetContest,_WriteContest,NULL,NULL,_ContestOver,NULL },
    { 114,"MMC3, other order",_ResetReplaced,_Write114,_WriteReplaced,NULL,NULL,MMC3Wait },
    { 115,"MMC3, or 32K",_ResetReplaced,MMC3Write,_WriteReplaced,NULL,NULL,MMC3Wait },
    { 118,"TxSROM",_Reset118,_Write118,NULL,NULL,NULL,MMC3Wait },
    { 119,"TQROM",_ResetBoth,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 154,"Namco 3453",_Reset206,_Write206,NULL,ARCRead206,NULL,NULL },
    { 155,"MMC1A",_ResetMMC1,_WriteMMC1,NULL,NULL,NULL,NULL },
    { 165,"MMC3 and MMC2",_Reset165,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 182,"MMC3, other order",_ResetReplaced,_Write114,_WriteReplaced,NULL,NULL,MMC3Wait },
    { 187,"MMC3, or 32K",_ResetReplaced,MMC3Write,_WriteReplaced,_Read187,NULL,MMC3Wait },
    { 189,"MMC3, 32K",_Reset189,MMC3Write,_Write189,NULL,NULL,MMC3Wait },
    { 191,"MMC3, 2K of RAM",_ResetBoth,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 192,"MMC3, 4K of RAM",_ResetBoth,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 194,"MMC3, 2K of RAM",_ResetBoth,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 195,"MMC3, 4K of RAM",_ResetBoth,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 205,"MMC3, 4 games",_ResetOuter,MMC3Write,_Write205,NULL,NULL,MMC3Wait },
    { 206,"DxROM, Namco 108",_Reset206,_Write206,NULL,ARCRead206,NULL,NULL },
    { 250,"MMC3, by address",MMC3Reset,_Write250,NULL,NULL,NULL,MMC3Wait },
    { 0,NULL,NULL,NULL,NULL,NULL,NULL,NULL }
};
