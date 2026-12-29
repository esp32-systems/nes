// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_simple.c
//      Purpose :   Mappers that are only a register or two : unlicensed games, many games in one, and new ones
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Many of them don't look at the data that is written, but at the address.
//

#include <string.h>
#include "nes_mapper.h"

static uint8_t regs[8];                                                             // Whatever the mapper has
static uint8_t blank[0x400];

static void _Side(bool isHorizontal) { MAPMirror(isHorizontal ? MIRROR_HORIZONTAL : MIRROR_VERTICAL); }
static void _Same(int bank) { MAPPrg16(0,bank);MAPPrg16(1,bank); }                  // 16K, twice
static void _Either(bool isWhole,int bank) { if (isWhole) MAPPrg32(bank >> 1); else _Same(bank); } // 32K, or that
static void _Reset32(void) { memset(regs,0,sizeof(regs));MAPPrg32(0); }
static void _Reset32None(void) { _Reset32();MAPLowNone(); }
static void _ResetLatch(void) { memset(regs,0,sizeof(regs));mapper->write(0x8000,0); }

// *******************************************************************************************
//
//                                      One game
//
// *******************************************************************************************

static void _Write11(uint16_t address,uint8_t data) { MAPPrg32(data & 3);MAPChr8(data >> 4); }
static void _Write29(uint16_t address,uint8_t data) { MAPPrg16(0,(data >> 2) & 7);MAPChr8(data & 3); }
static void _Write38(uint16_t address,uint8_t data) { if (address >= 0x7000) { MAPPrg32(data & 3);MAPChr8((data >> 2) & 3); } }
static void _Write70(uint16_t address,uint8_t data) {
    MAPPrg16(0,(data >> 4) & 7);MAPChr8(data & 15);
    if (cartridge.mapper == 152) MAPMirror((data & 0x80) ? MIRROR_HIGH : MIRROR_LOW);
}
static void _Write71(uint16_t address,uint8_t data) {
    if (address >= 0xC000) MAPPrg16(0,data & 15);
    else if ((address & 0xF000) == 0x9000) MAPMirror((data & 0x10) ? MIRROR_HIGH : MIRROR_LOW); // Fire Hawk
}
static void _Write94(uint16_t address,uint8_t data) { MAPPrg16(0,(data >> 2) & 7); }
static void _Write180(uint16_t address,uint8_t data) { MAPPrg16(1,data & 7); }
static void _Reset180(void) { MAPPrg16(0,0);MAPPrg16(1,0); }
static void _Write107(uint16_t address,uint8_t data) { MAPPrg32(data >> 1);MAPChr8(data); }
static void _Write241(uint16_t address,uint8_t data) { MAPPrg32(data);if (cartridge.mapper == 177) _Side((data & 0x20) != 0); }
static void _Write240(uint16_t address,uint8_t data) { if (address < 0x6000) { MAPPrg32(data >> 4);MAPChr8(data & 15); } else if (cartridge.wramSize > 0) cartridge.wram[address & 0x1FFF] = data; }

//
//      185 : the patterns can only be read if the right number was written, so that a copy doesn't work.
//
static void _Write185(uint16_t address,uint8_t data) {
    const int s = cartridge.submapper;
    const bool isOn = (s >= 4) ? (data & 3) == s - 4 : (data & 15) != 0 && data != 0x13;
    if (isOn) { MAPChr8(0);return; }
    MCHSyncPicture();
    memset(blank,0xFF,sizeof(blank));
    for (int i = 0;i < 8;i++) ppu.chr[i] = ppu.chrSprites[i] = blank;
}

//
//      30 : UNROM 512, which new games use. (Its flash can't be written.) 111 : GTROM. 28 : Action 53. 31 : 4K banks, for music
//
static void _Write30(uint16_t address,uint8_t data) {
    MAPPrg16(0,data & 31);MAPChr8((data >> 5) & 3);
    if (cartridge.hasFourScreens && !cartridge.isVertical) {                        // (The file says so in that way.)
        cartridge.hasFourScreens = false;MAPMirror((data & 0x80) ? MIRROR_HIGH : MIRROR_LOW);cartridge.hasFourScreens = true;
    }
}
static void _Write111(uint16_t address,uint8_t data) {
    if ((address & 0x5000) != 0x5000) return;
    MAPPrg32(data & 15);MAPChr8((data >> 4) & 1);
    for (int i = 0;i < 4;i++) MAPNames(i,i);
}
static void _Reset111(void) { MAPLowNone();_Write111(0x5000,0); }

static void _Map28(void) {
    const int mode = regs[2],outer = regs[3] << 1,mask = (2 << ((mode >> 4) & 3)) - 1;
    static const uint8_t mirrors[4] = { MIRROR_LOW,MIRROR_HIGH,MIRROR_VERTICAL,MIRROR_HORIZONTAL };
    MAPMirror(mirrors[mode & 3]);MAPChr8(regs[0] & 3);
    const int inner = (outer & ~mask) | (regs[1] & mask);
    switch ((mode >> 2) & 3) {
        case 2: MAPPrg16(0,outer);MAPPrg16(1,inner);break;
        case 3: MAPPrg16(0,inner);MAPPrg16(1,outer | 1);break;
        default: for (int i = 0;i < 2;i++) MAPPrg16(i,(outer & ~mask) | (((regs[1] << 1) | i) & mask));
    }
}
static void _WriteLow28(uint16_t address,uint8_t data) { if ((address & 0xF000) == 0x5000) regs[7] = data; }
static void _Write28(uint16_t address,uint8_t data) {
    const int n = ((regs[7] >> 6) & 2) | (regs[7] & 1);
    regs[n] = data;
    if (n < 2 && !(regs[2] & 2)) regs[2] = (regs[2] & ~1) | ((data >> 4) & 1);      // The name table, with one screen
    _Map28();
}
static void _Reset28(void) { memset(regs,0,sizeof(regs));regs[3] = 0xFF;_Map28(); }

static void _Write31(uint16_t address,uint8_t data) {
    if ((address & 0xF000) != 0x5000) return;
    const int page = 16 + (address & 7) * 2;
    const uint8_t *p = MCHBias(cartridge.prg + (data % (cartridge.prgSize >> 12)) * 0x1000,page * 0x800);
    mchRead[page] = mchRead[page + 1] = p;
}
static void _Reset31(void) { MAPLowNone();_Write31(0x5007,0xFF); }

// *******************************************************************************************
//
//                                Sachen's, and others like them
//
// *******************************************************************************************

static bool _Is41xx(uint16_t address) { return (address & 0xE100) == 0x4100; }
static void _Write79(uint16_t address,uint8_t data) {
    if (cartridge.mapper != 148 && !_Is41xx(address)) return;
    if (cartridge.mapper == 113) { MAPPrg32((data >> 3) & 7);MAPChr8((data & 7) | ((data >> 3) & 8));_Side(!(data & 0x80)); }
    else { MAPPrg32((data >> 3) & 1);MAPChr8(data & 7); }
}
static void _Write133(uint16_t address,uint8_t data) { if (_Is41xx(address)) { MAPPrg32((data >> 2) & 1);MAPChr8(data & 3); } }
static int _Read143(uint16_t address) { return _Is41xx(address) ? (~address & 0x3F) | 0x40 : -1; }
static void _Write145(uint16_t address,uint8_t data) { if (cartridge.mapper == 149 || _Is41xx(address)) MAPChr8(data >> 7); }

static uint8_t r[8];                                                                // Their chip's eight registers
static int _Read150(uint16_t address) { return ((address & 0xC101) == 0x4101) ? r[regs[0]] : -1; }
static void _Reset150(void) { _Reset32();memset(r,0,sizeof(r));MAPLowNone(); }
static void _Write150(uint16_t address,uint8_t data) {
    if ((address & 0xC101) == 0x4100) { regs[0] = data & 7;return; }
    if ((address & 0xC101) != 0x4101) return;
    r[regs[0]] = data & 7;
    MAPPrg32(r[5] & 3);
    if (cartridge.mapper == 150 && cartridge.submapper == 1) MAPChr8((r[4] & 1) | ((r[6] & 3) << 1)); // (The old copy of Poker III was read out in this order)
    else if (cartridge.mapper == 150) MAPChr8(((r[4] & 1) << 2) | (r[6] & 3)); else MAPChr8((r[2] & 1) | ((r[4] & 1) << 1) | ((r[6] & 3) << 2));
    static const uint8_t names[4][4] = { { 0,0,0,1 },{ 0,0,1,1 },{ 0,1,0,1 },{ 1,1,1,1 } };
    for (int i = 0;i < 4;i++) MAPNames(i,names[(r[7] >> 1) & 3][i]);
}

static void _Write193(uint16_t address,uint8_t data) {
    if (address < 0x6000) return;
    switch (address & 7) {
        case 0: MAPChr4(0,data >> 2);break;
        case 1: MAPChr2(2,data >> 1);break;
        case 2: MAPChr2(3,data >> 1);break;
        case 3: MAPPrg8(0,data & 15);break;
        case 4: _Side(data & 1);break;
    }
}
static void _Reset193(void) { MAPLowNone();for (int i = 1;i < 4;i++) MAPPrg8(i,i - 4); }

static void _Write156(uint16_t address,uint8_t data) {
    static uint8_t low[8],high[8];
    if (address >= 0xC020) return;
    const int n = (address & 3) | ((address >> 1) & 4);
    if (address < 0xC000) return;
    if (address < 0xC010) { if (address & 4) high[n] = data; else low[n] = data;MAPChr1(n,low[n] | (high[n] << 8)); }
    if (address == 0xC010) MAPPrg16(0,data);
    if (address == 0xC014) _Side(data & 1);
}
static void _Reset156(void) { MAPMirror(MIRROR_LOW); }

static void _Write246(uint16_t address,uint8_t data) {
    if (address >= 0x6800 && address < 0x7000) cartridge.wram[address & 0x1FFF] = data;
    if (address < 0x6000 || address >= 0x6800) return;
    if (address & 4) MAPChr2(address & 3,data); else MAPPrg8(address & 3,data);
}
static int _Read246(uint16_t address) { return (address >= 0x6800 && address < 0x7000) ? cartridge.wram[address & 0x1FFF] : -1; }
static void _Reset246(void) { MAPLowNone();MAPPrg8(3,-1); }

// *******************************************************************************************
//
//                                  Many games in one
//
// *******************************************************************************************

static void _Write15(uint16_t address,uint8_t data) {
    const int bank = data & 0x3F,half = data >> 7;
    _Side((data & 0x40) != 0);
    switch (address & 3) {
        case 0: MAPPrg16(0,bank);MAPPrg16(1,bank | 1);break;
        case 1: MAPPrg16(0,bank);MAPPrg16(1,bank | 7);break;
        case 2: for (int i = 0;i < 4;i++) MAPPrg8(i,(bank << 1) | half);break;
        case 3: _Same(bank);break;
    }
}
static void _WriteLow41(uint16_t address,uint8_t data) {
    if (address < 0x6000 || address >= 0x6800) return;
    regs[0] = address & 0x3F;
    MAPPrg32(address & 7);_Side((address & 0x20) != 0);MAPChr8(((regs[0] >> 1) & 0x0C) | regs[1]);
}
static void _Write41(uint16_t address,uint8_t data) { if (regs[0] & 4) { regs[1] = data & 3;MAPChr8(((regs[0] >> 1) & 0x0C) | regs[1]); } }
static void _Map46(void) { MAPPrg32(((regs[0] & 15) << 1) | (regs[1] & 1));MAPChr8(((regs[0] >> 4) << 3) | ((regs[1] >> 4) & 7)); }
static void _WriteLow46(uint16_t address,uint8_t data) { if (address >= 0x6000) { regs[0] = data;_Map46(); } }
static void _Write46(uint16_t address,uint8_t data) { regs[1] = data;_Map46(); }
static void _Write58(uint16_t address,uint8_t data) { _Either(!(address & 0x40),address & 7);MAPChr8((address >> 3) & 7);_Side((address & 0x80) != 0); }
static void _Write61(uint16_t address,uint8_t data) { _Either(!(address & 0x10),((address & 15) << 1) | ((address >> 5) & 1));_Side((address & 0x80) != 0); }
static void _Write62(uint16_t address,uint8_t data) {
    _Either(!(address & 0x20),((address >> 8) & 0x3F) | (address & 0x40));
    MAPChr8(((address & 0x1F) << 2) | (data & 3));_Side((address & 0x80) != 0);
}
static void _Write200(uint16_t address,uint8_t data) { _Same(address & 15);MAPChr8(address & 15);_Side((address & ((cartridge.submapper == 1) ? 4 : 8)) != 0); }
static void _Write201(uint16_t address,uint8_t data) { MAPPrg32(address & 0xFF);MAPChr8(address & 0xFF); }
static void _Write202(uint16_t address,uint8_t data) { const int n = (address >> 1) & 7;_Either((address & 9) == 9,n);MAPChr8(n);_Side(address & 1); }
static void _Write203(uint16_t address,uint8_t data) { _Same(data >> 2);MAPChr8(data & 3); }
static void _Write212(uint16_t address,uint8_t data) { _Either((address & 0x4000) != 0,address & 7);MAPChr8(address & 7);_Side((address & 8) != 0); }
static void _Reset212(void) { _ResetLatch();MAPLowNone(); }
static int _Read212(uint16_t address) { return (address >= 0x6000) ? ((address & 0x10) ? 0 : 0x80) : -1; }
static void _Write216(uint16_t address,uint8_t data) { MAPPrg32(address & 1);MAPChr8((address >> 1) & 7); }
static int _Read216(uint16_t address) { return (address >= 0x5000 && address < 0x6000) ? 0 : -1; }

static void _Write225(uint16_t address,uint8_t data) {
    const int high = (address >> 8) & 0x40;
    _Either(!(address & 0x1000),((address >> 6) & 0x3F) | high);MAPChr8((address & 0x3F) | high);_Side((address & 0x2000) != 0);
}
static void _WriteLow225(uint16_t address,uint8_t data) { if (address >= 0x5800 && address < 0x6000) regs[address & 3] = data & 15; }
static int _Read225(uint16_t address) { return (address >= 0x5800 && address < 0x6000) ? regs[address & 3] : -1; }
static void _Write226(uint16_t address,uint8_t data) {
    regs[address & 1] = data;
    _Either(!(regs[0] & 0x20),(regs[0] & 0x1F) | ((regs[0] >> 2) & 0x20) | ((regs[1] & 1) << 6));_Side(!(regs[0] & 0x40));
}
static void _Write227(uint16_t address,uint8_t data) {
    const int bank = ((address >> 2) & 0x1F) | ((address >> 3) & 0x20);
    if (address & 0x80) _Either((address & 1) != 0,bank);
    else { MAPPrg16(0,(address & 1) ? bank & ~1 : bank);MAPPrg16(1,(address & 0x200) ? bank | 7 : bank & ~7); }
    _Side((address & 2) != 0);
}
static void _Write228(uint16_t address,uint8_t data) {
    int chip = (address >> 11) & 3;
    if (chip == 3) chip = 2;                                                        // There are three : 0, 1 and 3
    _Either(!(address & 0x20),((address >> 6) & 0x1F) | (chip << 5));
    MAPChr8(((address & 15) << 2) | (data & 3));_Side((address & 0x2000) != 0);
}
static void _Write229(uint16_t address,uint8_t data) {
    const int bank = address & 0x1F;
    if (bank < 2) MAPPrg32(0); else _Same(bank);
    MAPChr8(bank);_Side((address & 0x20) != 0);
}
static void _Write231(uint16_t address,uint8_t data) {
    const int bank = address & 0x1E;
    MAPPrg16(0,bank);MAPPrg16(1,bank | ((address >> 5) & 1));_Side((address & 0x80) != 0);
}
static void _Write232(uint16_t address,uint8_t data) {
    if (address < 0xC000) regs[0] = (cartridge.submapper == 1) ? ((data >> 1) & 8) | ((data & 8) >> 1) : (data >> 1) & 0x0C;
    else regs[1] = data & 3;
    MAPPrg16(0,regs[0] | regs[1]);MAPPrg16(1,regs[0] | 3);
}
static void _Write242(uint16_t address,uint8_t data) {
    const int bank = (address >> 2) & 0x1F;
    if (address & 0x80) _Either((address & 1) != 0,bank);
    else { MAPPrg16(0,(address & 1) ? bank & ~1 : bank);MAPPrg16(1,(address & 0x200) ? bank | 7 : bank & ~7); }
    _Side((address & 2) != 0);
}

const MAPPER mappersSimple[] = {
    { 11,"Color Dreams",_Reset32,_Write11,NULL,NULL,NULL,NULL },
    { 15,"100 in 1",_ResetLatch,_Write15,NULL,NULL,NULL,NULL },
    { 28,"Action 53",_Reset28,_Write28,_WriteLow28,NULL,NULL,NULL },
    { 29,"Sealie RET-CUFROM",NULL,_Write29,NULL,NULL,NULL,NULL },
    { 30,"UNROM 512",_ResetLatch,_Write30,NULL,NULL,NULL,NULL },
    { 31,"4K banks",_Reset31,NULL,_Write31,NULL,NULL,NULL },
    { 38,"Bit Corp.",_Reset32None,NULL,_Write38,NULL,NULL,NULL },
    { 41,"Caltron 6 in 1",_Reset32None,_Write41,_WriteLow41,NULL,NULL,NULL },
    { 46,"Rumble Station",_Reset32None,_Write46,_WriteLow46,NULL,NULL,NULL },
    { 58,"Many in 1",_ResetLatch,_Write58,NULL,NULL,NULL,NULL },
    { 61,"20 in 1",_ResetLatch,_Write61,NULL,NULL,NULL,NULL },
    { 62,"700 in 1",_ResetLatch,_Write62,NULL,NULL,NULL,NULL },
    { 70,"Bandai 74HC161",NULL,_Write70,NULL,NULL,NULL,NULL },
    { 71,"Camerica",NULL,_Write71,NULL,NULL,NULL,NULL },
    { 79,"NINA-003, NINA-006",_Reset32None,NULL,_Write79,NULL,NULL,NULL },
    { 94,"UN1ROM",NULL,_Write94,NULL,NULL,NULL,NULL },
    { 107,"Magic Dragon",_Reset32,_Write107,NULL,NULL,NULL,NULL },
    { 111,"GTROM",_Reset111,NULL,_Write111,NULL,NULL,NULL },
    { 113,"HES NTD-8",_Reset32None,NULL,_Write79,NULL,NULL,NULL },
    { 133,"Sachen 3009",_Reset32None,NULL,_Write133,NULL,NULL,NULL },
    { 143,"Sachen TCA01",MAPLowNone,NULL,NULL,_Read143,NULL,NULL },
    { 145,"Sachen SA-72007",MAPLowNone,NULL,_Write145,NULL,NULL,NULL },
    { 146,"Sachen 3015",_Reset32None,NULL,_Write79,NULL,NULL,NULL },
    { 148,"Sachen SA-008-A",_Reset32,_Write79,NULL,NULL,NULL,NULL },
    { 149,"Sachen SA-0036",NULL,_Write145,NULL,NULL,NULL,NULL },
    { 150,"Sachen SA-015",_Reset150,NULL,_Write150,_Read150,NULL,NULL },
    { 152,"Bandai, one screen",NULL,_Write70,NULL,NULL,NULL,NULL },
    { 156,"DAOU",_Reset156,_Write156,NULL,NULL,NULL,NULL },
    { 177,"Hengge",_Reset32,_Write241,NULL,NULL,NULL,NULL },
    { 180,"UNROM, other half",_Reset180,_Write180,NULL,NULL,NULL,NULL },
    { 185,"CNROM, protected",NULL,_Write185,NULL,NULL,NULL,NULL },
    { 193,"NTDEC TC-112",_Reset193,NULL,_Write193,NULL,NULL,NULL },
    { 200,"Many in 1",_ResetLatch,_Write200,NULL,NULL,NULL,NULL },
    { 201,"Many in 1",_ResetLatch,_Write201,NULL,NULL,NULL,NULL },
    { 202,"150 in 1",_ResetLatch,_Write202,NULL,NULL,NULL,NULL },
    { 203,"35 in 1",_ResetLatch,_Write203,NULL,NULL,NULL,NULL },
    { 212,"300 in 1",_Reset212,_Write212,NULL,_Read212,NULL,NULL },
    { 213,"Many in 1",_ResetLatch,_Write58,NULL,NULL,NULL,NULL },
    { 216,"Magic Jewelry 2",_ResetLatch,_Write216,NULL,_Read216,NULL,NULL },
    { 225,"52 in 1",_ResetLatch,_Write225,_WriteLow225,_Read225,NULL,NULL },
    { 226,"76 in 1",_ResetLatch,_Write226,NULL,NULL,NULL,NULL },
    { 227,"1200 in 1",_ResetLatch,_Write227,NULL,NULL,NULL,NULL },
    { 228,"Action 52",_ResetLatch,_Write228,NULL,NULL,NULL,NULL },
    { 229,"31 in 1",_ResetLatch,_Write229,NULL,NULL,NULL,NULL },
    { 231,"20 in 1",_ResetLatch,_Write231,NULL,NULL,NULL,NULL },
    { 232,"Camerica Quattro",_ResetLatch,_Write232,NULL,NULL,NULL,NULL },
    { 240,"C&E",_Reset32,NULL,_Write240,NULL,NULL,NULL },
    { 241,"BNROM, with RAM",_Reset32,_Write241,NULL,NULL,NULL,NULL },
    { 242,"Waixing",_ResetLatch,_Write242,NULL,NULL,NULL,NULL },
    { 243,"Sachen SA-020A",_Reset150,NULL,_Write150,_Read150,NULL,NULL },
    { 246,"Fong Shen Bang",_Reset246,NULL,_Write246,_Read246,NULL,NULL },
    { 255,"110 in 1",_ResetLatch,_Write225,_WriteLow225,_Read225,NULL,NULL },
    { 0,NULL,NULL,NULL,NULL,NULL,NULL,NULL }
};
