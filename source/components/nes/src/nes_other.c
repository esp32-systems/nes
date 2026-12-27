// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_other.c
//      Purpose :   Unlicensed mappers with counters, or that are otherwise strange
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "nes_mapper.h"

static uint8_t regs[16];
static CYCLES counter;
static void _Clear(void) { memset(regs,0,sizeof(regs));CYCSet(&counter,0,false); }
static void _Finished(void) { MCHMapperIRQ(mapEventAt,true);CYCSet(&counter,0,false); }
static void _Side(bool isHorizontal) { MAPMirror(isHorizontal ? MIRROR_HORIZONTAL : MIRROR_VERTICAL); }
static void _NextLine(void) { mapEventAt = MCHCycleOf(PPUTimeOf(ppu.line + 1,2));MCHPlan(); }

// *******************************************************************************************
//
//                               J.Y. Company's : 35, 90, 209, 211
//
// *******************************************************************************************

//
//      Its counter may count cycles, or what the picture chip does : 8 times a line that its line 12 rises, or 170 that it reads.
//      Those are done for all of a line as it starts.
//
static struct {
    uint8_t prg[4],chrLow[8],chrHigh[8],names[8],mode,mirror,choice,outer,irqMode,prescaler,counter,change,a,b,total,test,latch[2];
    bool isEnabled;
} jy;

static int _Reversed(int bank) { int r = 0;for (int i = 0;i < 7;i++) if (bank & (1 << i)) r |= 0x40 >> i;return r; }

static void _MapJY(void) {
    const int outer = (jy.outer >> 1) & 3,mode = jy.mode & 3;
    const bool isLast = !(jy.mode & 4);
    int low;
    if (mode == 0) { const int bank = isLast ? 15 : jy.prg[3] & 15;MAPPrg32((outer << 4) | bank);low = (jy.prg[3] << 2) | 3; }
    else if (mode == 1) { MAPPrg16(0,(outer << 5) | (jy.prg[1] & 31));MAPPrg16(1,(outer << 5) | (isLast ? 31 : jy.prg[3] & 31));low = (jy.prg[3] << 1) | 1; }
    else {
        for (int i = 0;i < 4;i++) {
            const int bank = (i == 3 && isLast) ? 63 : (mode == 3) ? _Reversed(jy.prg[i]) : jy.prg[i];
            MAPPrg8(i,(outer << 6) | (bank & 63));
        }
        low = (mode == 3) ? _Reversed(jy.prg[3]) : jy.prg[3];
    }
    if (jy.mode & 0x80) MAPLowPrg((outer << 6) | (low & 63)); else MAPLowRAM(0,true);

    const int size = 8 >> ((jy.mode >> 3) & 3);
    const int mask = (jy.outer & 0x20) ? 0x1FF : 0xFF,above = ((jy.outer & 0x18) << 6) | ((jy.outer & 0x20) ? 0 : (jy.outer & 1) << 8);
    for (int i = 0;i < 8;i++) {
        int r = i & ~(size - 1);
        if (size == 4 && (jy.outer & 0x80)) r += jy.latch[i >> 2] * 2;
        const int bank = (jy.chrLow[r] | (jy.chrHigh[r] << 8)) * size + (i & (size - 1));
        MAPChr1(i,(bank & mask) | above);
    }

    const bool canChoose = cartridge.mapper != 90;
    if (canChoose && ((jy.mode & 0x20) || cartridge.mapper == 211)) {
        for (int i = 0;i < 4;i++) {
            if (!(jy.mode & 0x40) && !((jy.names[i] ^ jy.choice) & 0x80)) MAPNames(i,jy.names[i] & 1);
            else MAPNamesAt(i,cartridge.chr + ((jy.names[i] | (jy.names[4 + i] << 8)) % MAPChrBanks()) * 0x400,NULL);
        }
    } else if (canChoose && (jy.mirror & 8)) for (int i = 0;i < 4;i++) MAPNames(i,jy.names[i] & 1);
    else { static const uint8_t m[4] = { MIRROR_VERTICAL,MIRROR_HORIZONTAL,MIRROR_LOW,MIRROR_HIGH };MAPMirror(m[jy.mirror & 3]); }
}

static void _FetchedJY(uint32_t address) {
    const uint32_t tile = address & 0xFF0;
    if (!(jy.outer & 0x80) || (tile != 0xFD0 && tile != 0xFE0)) return;
    const int side = (address >> 12) & 1,now = tile == 0xFE0;
    if (jy.latch[side] != now) { jy.latch[side] = now;_MapJY(); }
}

static inline int _MaskJY(void) { return (jy.irqMode & 4) ? 7 : 0xFF; }

/**
 * @brief      How many counts there are until it wraps, and the same back again.
 */
static int32_t _LeftJY(void) {
    const int mask = _MaskJY();
    if ((jy.irqMode >> 6) == 1) return (mask + 1 - (jy.prescaler & mask)) + (0xFF - jy.counter) * (mask + 1);
    return (jy.prescaler & mask) + 1 + jy.counter * (mask + 1);
}
static void _SetLeftJY(int32_t left) {
    const int mask = _MaskJY();
    if (left <= 0) left = 1;
    if ((jy.irqMode >> 6) == 1) { jy.counter = 0xFF - (left - 1) / (mask + 1);jy.prescaler = mask - (left - 1) % (mask + 1); }
    else { jy.counter = (left - 1) / (mask + 1);jy.prescaler = (left - 1) % (mask + 1); }
}
static bool _IsCounting(void) { const int way = jy.irqMode >> 6;return jy.isEnabled && (way == 1 || way == 2); }

static void _GoJY(void) {
    if (!_IsCounting() || (jy.irqMode & 3) == 3) CYCSet(&counter,0,false);
    else if ((jy.irqMode & 3) == 0) CYCSet(&counter,_LeftJY(),true);
    else { counter.isOn = false;_NextLine(); }
}
static void _EventJY(void) {
    if ((jy.irqMode & 3) == 0) { MCHMapperIRQ(mapEventAt,true);_SetLeftJY(256 * (_MaskJY() + 1));_GoJY(); }
    else { MCHSyncPicture();_NextLine(); }
}
static void _LineJY(int line,bool isShown) {
    const int source = jy.irqMode & 3;
    if (!isShown || !_IsCounting() || source == 0 || source == 3) return;
    const int count = (source == 1) ? 8 : 170;
    int32_t left = _LeftJY();
    if (left <= count) {
        const int dot = (source == 1) ? 261 + (left - 1) * 8 : (left - 1) * 2;
        MCHMapperIRQ(MCHCycleOf(ppu.at + dot * ppu.dotTime),true);
        left += 256 * (_MaskJY() + 1);
    }
    _SetLeftJY(left - count);
}

static void _WriteJY(uint16_t address,uint8_t data) {
    const int n = address & 7,page = address >> 12;
    if (page == 0xC) {
        MCHSyncPicture();
        if (counter.isOn) _SetLeftJY(CYCGet(&counter));
        switch (n) {
            case 0: jy.isEnabled = data & 1;break;
            case 1: jy.irqMode = data;break;
            case 2: jy.isEnabled = false;break;
            case 3: jy.isEnabled = true;break;
            case 4: jy.prescaler = data ^ jy.change;break;
            case 5: jy.counter = data ^ jy.change;break;
            case 6: jy.change = data;break;
        }
        if (!jy.isEnabled) { jy.prescaler = 0;MCHMapperIRQ(0,false); }
        _GoJY();
        return;
    }
    if (address & 0x800) return;
    switch (page) {
        case 0x8: jy.prg[n & 3] = data;break;
        case 0x9: jy.chrLow[n] = data;break;
        case 0xA: jy.chrHigh[n] = data;break;
        case 0xB: jy.names[n] = data;break;
        case 0xD: if ((n & 3) == 0) jy.mode = data; else if ((n & 3) == 1) jy.mirror = data; else if ((n & 3) == 2) jy.choice = data; else jy.outer = data;break;
    }
    _MapJY();
}
static void _WriteLowJY(uint16_t address,uint8_t data) {
    switch (address & 0xF803) {
        case 0x5800: jy.a = data;break;
        case 0x5801: jy.b = data;break;
        case 0x5802: jy.total += data;break;
        case 0x5803: jy.total = 0;jy.test = data;break;
    }
}
static int _ReadLowJY(uint16_t address) {
    if (address == 0x5000 || address == 0x5400 || address == 0x5C00) return 0;      // Which of the names it may have
    switch (address & 0xF803) {
        case 0x5800: return (jy.a * jy.b) & 0xFF;
        case 0x5801: return (jy.a * jy.b) >> 8;
        case 0x5802: return jy.total;
        case 0x5803: return jy.test;
    }
    return -1;
}
static void _ResetJY(void) {
    memset(&jy,0,sizeof(jy));_Clear();
    ppu.fetched = _FetchedJY;ppu.lineStarts = _LineJY;_MapJY();
}

// *******************************************************************************************
//
//                                         91 and 83
//
// *******************************************************************************************

static void _EveryLine(void) { MCHSyncPicture();if (regs[0] != 0) _NextLine(); else CYCSet(&counter,0,false); }

static void _Write91(uint16_t address,uint8_t data) {
    if (address >= 0x8000) { regs[1] = address & 7;return; }
    if (address < 0x6000) return;
    const int n = address & 7;
    if (address < 0x7000) {
        if (cartridge.submapper != 1 || n < 4) MAPChr2(n & 3,data | ((regs[1] & 1) << 8));
        else if (n < 6) _Side(n == 4);
        else if (n == 6) regs[2] = data; else regs[3] = data;
        return;
    }
    switch (n & ((cartridge.submapper == 1) ? 7 : 3)) {
        case 0: case 1: MAPPrg8(n & 1,(data & 15) | ((regs[1] & 6) << 3));break;
        case 2: case 6: MCHSyncPicture();MCHMapperIRQ(0,false);regs[0] = 0;CYCSet(&counter,0,false);break;
        case 3: case 7:
            MCHSyncPicture();
            if (cartridge.submapper == 1) CYCSet(&counter,((regs[2] | (regs[3] << 8)) * 4) / 5,true); // It counts 5 every 4 cycles
            else { regs[0] = 64;_NextLine(); }                                      // 64 rises : 8 lines
            break;
    }
}
static void _Event91(void) { if (cartridge.submapper == 1) _Finished(); else _EveryLine(); }
static void _Line91(int line,bool isShown) {
    if (!isShown || regs[0] == 0) return;
    if (regs[0] <= 8) MCHMapperIRQ(MCHCycleOf(ppu.at + (261 + (regs[0] - 1) * 8) * ppu.dotTime),true);
    regs[0] = (regs[0] <= 8) ? 0 : regs[0] - 8;
}
static void _Reset91(void) { _Clear();MAPLowNone();ppu.lineStarts = _Line91; }

static struct { uint8_t base,mode,prg[4],scratch[4];uint16_t counter;bool isRises,isCounting; } m83;

static void _Map83(void) {
    const int outer = (m83.base & 0x30) << 1;
    if (m83.mode & 0x10) { for (int i = 0;i < 3;i++) MAPPrg8(i,(m83.prg[i] & 0x1F) | outer);MAPPrg8(3,0x1F | outer); }
    else { MAPPrg16(0,m83.base & 0x3F);MAPPrg16(1,(m83.mode & 8) ? m83.base & 0x3F : (m83.base & 0x30) | 0x0F); }
    if (cartridge.submapper == 2) MAPLowRAM(m83.base >> 6,true);
    else if (m83.mode & 0x20) MAPLowPrg((m83.prg[3] & 0x1F) | outer); else MAPLowNone();
    static const uint8_t m[4] = { MIRROR_VERTICAL,MIRROR_HORIZONTAL,MIRROR_LOW,MIRROR_HIGH };
    MAPMirror(m[m83.mode & 3]);
}
static int32_t _Left83(void) { return (m83.mode & 0x40) ? m83.counter : (0x10000 - m83.counter) & 0xFFFF; }
static void _SetLeft83(int32_t left) { if (left < 0) left = 0;m83.counter = (m83.mode & 0x40) ? left : -left; }
static void _Go83(void) {
    if (!m83.isCounting || _Left83() == 0) CYCSet(&counter,0,false);
    else if (!m83.isRises) CYCSet(&counter,_Left83(),true);
    else { counter.isOn = false;_NextLine(); }
}
static void _Write83(uint16_t address,uint8_t data) {
    if (counter.isOn) _SetLeft83(CYCGet(&counter));
    switch (address & 0x8300) {
        case 0x8000: m83.base = data;_Map83();break;
        case 0x8100: { const int32_t left = _Left83();m83.mode = data;_SetLeft83(left);_Map83();break; }
        case 0x8200:
            MCHSyncPicture();
            if (address & 1) { m83.counter = (m83.counter & 0xFF) | (data << 8);m83.isCounting = (m83.mode & 0x80) != 0; }
            else { m83.counter = (m83.counter & 0xFF00) | data;MCHMapperIRQ(0,false); }
            break;
        case 0x8300:
            if (!(address & 0x10)) { m83.prg[address & 3] = data;_Map83(); }
            else if (address & 8) m83.isRises = data != 0;
            else {
                const int n = address & 7,above = (cartridge.submapper == 3) ? (m83.base & 0xC0) << 2 : (cartridge.submapper == 2) ? (m83.base & 0x30) << 4 : 0;
                if (cartridge.submapper != 1) MAPChr1(n,data | above);
                else if (n < 2 || n > 5) MAPChr2(n & 3,data);
            }
            break;
    }
    _Go83();
}
static void _Event83(void) {
    if (m83.isRises) { MCHSyncPicture();if (m83.isCounting) _NextLine(); else CYCSet(&counter,0,false);return; }
    m83.isCounting = false;m83.counter = 0;_Finished();
}
static void _Line83(int line,bool isShown) {
    if (!isShown || !m83.isCounting || !m83.isRises) return;
    const int32_t left = _Left83();
    if (left > 0 && left <= 8) { MCHMapperIRQ(MCHCycleOf(ppu.at + (261 + (left - 1) * 8) * ppu.dotTime),true);m83.isCounting = false; }
    _SetLeft83(left - 8);
}
static void _WriteLow83(uint16_t address,uint8_t data) { if ((address & 0xF100) == 0x5100) m83.scratch[address & 3] = data; }
static int _ReadLow83(uint16_t address) { return ((address & 0xF100) == 0x5100) ? m83.scratch[address & 3] : ((address & 0xF100) == 0x5000) ? 0 : -1; }
static void _Reset83(void) { _Clear();memset(&m83,0,sizeof(m83));if (cartridge.submapper == 0 && MAPChrBanks() > 256) cartridge.submapper = 1;ppu.lineStarts = _Line83;_Map83(); }

// *******************************************************************************************
//
//                        Super Mario Bros. 2 from a disk : 40, 42, 50, 142
//
// *******************************************************************************************

static void _Write40(uint16_t address,uint8_t data) {
    switch (address >> 13) {
        case 4: MCHMapperIRQ(0,false);CYCSet(&counter,0,false);break;
        case 5: CYCSet(&counter,4096,true);break;
        case 7: MAPPrg8(2,data & 7);break;
    }
}
static void _Reset40(void) { _Clear();MAPLowPrg(6);MAPPrg8(0,4);MAPPrg8(1,5);MAPPrg8(2,0);MAPPrg8(3,7); }

static void _Write42(uint16_t address,uint8_t data) {
    switch (address & 0xE003) {
        case 0x8000: if (!cartridge.isChrRAM) MAPChr8(data & 15);break;
        case 0xE000: MAPLowPrg(data & 15);break;
        case 0xE001: _Side((data & 8) != 0);break;
        case 0xE002: MCHMapperIRQ(0,false);CYCSet(&counter,(data & 2) ? 0x6000 : 0,(data & 2) != 0);break;
    }
}
static void _Reset42(void) { _Clear();MAPPrg32(-1);MAPLowPrg(0); }

static void _Write50(uint16_t address,uint8_t data) {
    if (address >= 0x6000) return;
    if ((address & 0x4120) == 0x4020) MAPPrg8(2,(data & 8) | ((data & 1) << 2) | ((data >> 1) & 3));
    if ((address & 0x4120) == 0x4120) {
        if (data & 1) { if (!counter.isOn) CYCSet(&counter,4096,true); } else { MCHMapperIRQ(0,false);CYCSet(&counter,0,false); }
    }
}
static void _Reset50(void) { _Clear();MAPLowPrg(15);MAPPrg8(0,8);MAPPrg8(1,9);MAPPrg8(2,0);MAPPrg8(3,11); }

static uint16_t reload;
static void _Write142(uint16_t address,uint8_t data) {
    const int n = (address >> 12) & 3;
    switch (address >> 12) {
        case 0x8: case 0x9: case 0xA: case 0xB: reload = (reload & ~(15 << (n * 4))) | ((data & 15) << (n * 4));break;
        case 0xC: MCHMapperIRQ(0,false);CYCSet(&counter,0x10000 - reload,(data & 15) != 0);break;
        case 0xD: MCHMapperIRQ(0,false);break;
        case 0xE: regs[0] = data & 7;break;
        case 0xF: if (regs[0] >= 1 && regs[0] <= 3) MAPPrg8(regs[0] - 1,data & 15); else if (regs[0] == 4) MAPLowPrg(data & 15);break;
    }
}
static void _Event142(void) { MCHMapperIRQ(mapEventAt,true);CYCSet(&counter,0x10000 - reload,true); }
static void _Reset142(void) { _Clear();reload = 0;MAPLowPrg(0);MAPPrg8(3,-1); }

// *******************************************************************************************
//
//                                           The rest
//
// *******************************************************************************************

static void _Write112(uint16_t address,uint8_t data) {
    switch (address & 0xE001) {
        case 0x8000: regs[0] = data & 7;break;
        case 0xA000:
            if (regs[0] < 2) MAPPrg8(regs[0],data);
            else if (regs[0] < 4) MAPChr2(regs[0] - 2,data >> 1);
            else MAPChr1(regs[0],data);
            break;
        case 0xE000: _Side(data & 1);break;
    }
}
static void _Reset112(void) { _Clear();MAPPrg8(0,0);MAPPrg8(1,1); }

static void _Map245(void) {                                                         // MMC3 with RAM : a pattern register is a bank of ROM
    mmc3.prgOr = (mmc3.banks[0] & 2) << 5;mmc3.prgAnd = 0x3F;
    if (cartridge.isChrRAM) { for (int i = 0;i < 4;i++) MAPPrg8(i,(MMC3Prg(i) & 0x3F) | mmc3.prgOr);for (int i = 0;i < 8;i++) MAPChr1(i,i ^ ((mmc3.select & 0x80) ? 4 : 0)); }
    else MMC3Map();
}
static void _Reset245(void) { MMC3Reset();mmc3.map = _Map245;_Map245(); }

static void _Write254(uint16_t address,uint8_t data) {                              // What is read from its RAM is wrong until it writes to $8000.
    if ((address & 0xE001) == 0x8000) regs[0] = 1;
    if ((address & 0xE001) == 0xA001) regs[1] = data;
    MMC3Write(address,data);
}
static int _Read254(uint16_t address) { return (address >= 0x6000) ? cartridge.wram[address & 0x1FFF] ^ (regs[0] ? 0 : regs[1]) : -1; }
static void _WriteLow254(uint16_t address,uint8_t data) { if (address >= 0x6000) cartridge.wram[address & 0x1FFF] = data; }
static void _Reset254(void) { _Clear();MMC3Reset();MAPLowNone(); }

//
//      162, 163, 164 : big Chinese games. The two halves of the pattern RAM may be changed halfway down the picture.
//
static void _Line163(int line,bool isShown) {
    if (!(regs[0] & 0x80)) return;
    if (line == 0 || line == 128) { MAPChr4(0,line >> 7);MAPChr4(1,line >> 7); }
}
static void _Map163(void) {
    if (cartridge.mapper == 164) {
        const int low = (regs[0] & 15) | ((regs[0] >> 1) & 0x10),high = (regs[1] & 3) << 5;
        if (regs[0] & 0x10) MAPPrg32((high >> 1) | (regs[0] & 15));
        else { MAPPrg16(0,high | low);MAPPrg16(1,high | ((regs[0] & 0x40) ? 0x1C | ((low & 1) << 1) : 0x1F)); }
        _Side((regs[0] & 0x10) && !(regs[3] & 0x80));
        return;
    }
    if (cartridge.mapper == 162) {
        int bank = (regs[0] & 0x0C) | ((regs[2] & 15) << 4);
        bank |= (regs[3] & 4) ? regs[0] & 3 : (regs[0] & 2) | ((regs[3] & 1) ? 1 : (regs[1] >> 1) & 1);
        MAPPrg32(bank);
    } else MAPPrg32((regs[3] & 4) ? (regs[0] & 15) | ((regs[2] & 15) << 4) : 3 | (regs[0] & 12) | ((regs[2] & 15) << 4));
    if (!(regs[0] & 0x80)) MAPChr8(0);
}
static void _Write163(uint16_t address,uint8_t data) {
    if ((address & 0xF000) != 0x5000) return;
    if (cartridge.mapper == 163 && (address & 0x0300) == 0x0100) { if (address & 1) { if (regs[5] && !data) regs[4] ^= 4;regs[5] = data; } else regs[4] = data & 4;return; }
    if (address < 0x5400) { regs[(address >> 8) & 3] = data;_Map163(); }
}
static int _Read163(uint16_t address) {
    if ((address & 0xF000) != 0x5000) return -1;
    return (cartridge.mapper == 163 && (address & 0x0700) == 0x0500) ? regs[4] ^ 4 : (cartridge.mapper == 164 && (address & 0x0700) == 0x0500) ? 4 : -1;
}
static void _Reset163(void) { _Clear();ppu.lineStarts = _Line163;_Map163(); }

const MAPPER mappersOther[] = {
    { 35,"J.Y. Company",_ResetJY,_WriteJY,_WriteLowJY,_ReadLowJY,_EventJY,NULL },
    { 40,"NTDEC 2722",_Reset40,_Write40,NULL,NULL,_Finished,NULL },
    { 42,"Kaiser, from disk",_Reset42,_Write42,NULL,NULL,_Finished,NULL },
    { 50,"SMB 2, from disk",_Reset50,NULL,_Write50,NULL,_Finished,NULL },
    { 83,"Cony",_Reset83,_Write83,_WriteLow83,_ReadLow83,_Event83,NULL },
    { 90,"J.Y. Company",_ResetJY,_WriteJY,_WriteLowJY,_ReadLowJY,_EventJY,NULL },
    { 91,"J.Y. 830118C",_Reset91,_Write91,_Write91,NULL,_Event91,NULL },
    { 112,"NTDEC ASDER",_Reset112,_Write112,NULL,NULL,NULL,NULL },
    { 142,"Kaiser 202",_Reset142,_Write142,NULL,NULL,_Event142,NULL },
    { 162,"Waixing FS304",_Reset163,NULL,_Write163,_Read163,NULL,NULL },
    { 163,"Nanjing FC-001",_Reset163,NULL,_Write163,_Read163,NULL,NULL },
    { 164,"Dongda PEC-9588",_Reset163,NULL,_Write163,_Read163,NULL,NULL },
    { 209,"J.Y. Company",_ResetJY,_WriteJY,_WriteLowJY,_ReadLowJY,_EventJY,NULL },
    { 211,"J.Y. Company",_ResetJY,_WriteJY,_WriteLowJY,_ReadLowJY,_EventJY,NULL },
    { 245,"MMC3, Waixing",_Reset245,MMC3Write,NULL,NULL,NULL,MMC3Wait },
    { 254,"MMC3, Pikachu Y2K",_Reset254,_Write254,_WriteLow254,_Read254,NULL,MMC3Wait },
    { 0,NULL,NULL,NULL,NULL,NULL,NULL,NULL }
};
