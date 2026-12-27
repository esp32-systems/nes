// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_copies.c
//      Purpose :   Mappers of cartridges that nobody licensed, from copies of others' chips
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      123, 215, 262 and 263 are MMC3 with its registers in another order, or others added. 137 to 139 and 141 are Sachen's 8259, which
//      hides eight registers behind two addresses. The rest are simple, or have a chip that only says that the cartridge is a real one.
//

#include <string.h>
#include "nes_mapper.h"

static uint8_t regs[8];
static void _Side(bool isHorizontal) { MAPMirror(isHorizontal ? MIRROR_HORIZONTAL : MIRROR_VERTICAL); }
static void _Clear(void) { memset(regs,0,sizeof(regs));MAPLowNone();MAPPrg32(0); }

// *******************************************************************************************
//
//                                          MMC3's
//
// *******************************************************************************************

static const uint8_t order123[8] = { 0,3,1,5,6,7,2,4 };

static void _Map123(void) {
    MMC3Map();
    if (!(regs[0] & 0x40)) return;
    const int bank = (regs[0] & 5) | ((regs[0] & 8) >> 2) | ((regs[0] & 0x20) >> 2);
    if (regs[0] & 2) MAPPrg32(bank >> 1); else { MAPPrg16(0,bank);MAPPrg16(1,bank); }
}
static void _WriteLow123(uint16_t address,uint8_t data) { if ((address & 0xF800) == 0x5800) { regs[address & 1] = data;_Map123(); } }
static void _Write123(uint16_t address,uint8_t data) { MMC3Write(address,((address & 0xE001) == 0x8000) ? (data & 0xC0) | order123[data & 7] : data); }
static void _Reset123(void) { _Clear();MMC3Reset();mmc3.map = _Map123;_Map123(); }

static void _Map215(void) {
    const bool isHalf = (regs[0] & 0x40) != 0;                                      // 128K at a time, not 256K
    mmc3.prgAnd = isHalf ? 0x0F : 0x1F;mmc3.chrAnd = isHalf ? 0x7F : 0xFF;
    mmc3.prgOr = ((regs[1] & 3) << 5) | (isHalf ? regs[1] & 0x10 : 0);
    mmc3.chrOr = ((regs[1] & 0x0C) << 6) | (isHalf ? (regs[1] & 0x20) << 2 : 0);
    MMC3Map();
    if (!(regs[0] & 0x80)) return;
    const int bank = ((regs[0] & 15) & (isHalf ? 7 : 15)) | (mmc3.prgOr >> 1);
    if (regs[0] & 0x20) MAPPrg32(bank >> 1); else { MAPPrg16(0,bank);MAPPrg16(1,bank); }
}
static void _WriteLow215(uint16_t address,uint8_t data) {
    if ((address & 0xF000) != 0x5000) return;
    const int n = address & 7;
    if (n < 2) { regs[n] = data;_Map215(); } else if (n == 7) regs[7] = data & 7;
}
static void _Write215(uint16_t address,uint8_t data) {
    static const uint8_t to[8][8] = {                                               // Which of MMC3's eight registers each address is
        { 0,1,2,3,4,5,6,7 },{ 3,2,0,4,1,5,6,7 },{ 0,1,2,3,4,5,6,7 },{ 5,0,1,2,3,7,6,4 },
        { 3,1,0,4,2,5,6,7 },{ 0,1,2,3,4,5,6,7 },{ 0,1,2,3,4,5,6,7 },{ 0,1,2,3,4,5,6,7 }
    };
    static const uint8_t order[8][8] = {
        { 0,1,2,3,4,5,6,7 },{ 0,2,6,1,7,3,4,5 },{ 0,5,4,1,7,2,6,3 },{ 0,6,3,7,5,2,4,1 },
        { 0,2,5,3,6,1,7,4 },{ 0,1,2,3,4,5,6,7 },{ 0,1,2,3,4,5,6,7 },{ 0,1,2,3,4,5,6,7 }
    };
    const int n = to[regs[7]][((address >> 12) & 6) | (address & 1)];
    MMC3Write(0x8000 | ((n & 6) << 12) | (n & 1),(n == 0) ? (data & 0xC0) | order[regs[7]][data & 7] : data);
}
static void _Reset215(void) { _Clear();regs[1] = 0x0F;MMC3Reset();mmc3.map = _Map215;_Map215(); }

static void _Map262(void) {                                                         // Street Heroes : another bit for each 2K of patterns, or its RAM
    static const uint8_t bits[4] = { 8,4,1,2 };
    for (int i = 0;i < 4;i++) MAPPrg8(i,MMC3Prg(i));
    for (int i = 0;i < 8;i++) if (regs[0] & 0x40) MAPChrRAM1(i,i); else MAPChr1(i,MMC3Chr(i) | ((regs[0] & bits[i >> 1]) ? 0x100 : 0));
}
static void _WriteLow262(uint16_t address,uint8_t data) { if (address == 0x4100) { regs[0] = data;_Map262(); } }
static int _Read262(uint16_t address) { return (address == 0x4100) ? 0 : -1; }
static void _Reset262(void) { _Clear();MMC3Reset();mmc3.map = _Map262;_Map262(); }

static void _Write263(uint16_t address,uint8_t data) {
    data = (data & 0xD8) | ((data & 0x20) >> 4) | ((data & 4) << 3) | ((data & 2) >> 1) | ((data & 1) << 2);
    if (address == 0x9000) address = 0x8001; else if (address == 0xD000) address = 0xC001; else if (address == 0xF000) address = 0xE001;
    MMC3Write(address,data);
}

// *******************************************************************************************
//
//                                      Sachen's 8259
//
// *******************************************************************************************

static void _Map8259(void) {
    const uint8_t *r = regs;
    const bool isSame = (r[7] & 1) != 0;                                            // All of them have the first's bank
    MAPPrg32(r[5] & 7);
    if (!cartridge.isChrRAM) for (int i = 0;i < 4;i++) {
        const int low = r[isSame ? 0 : i] & 7,bank = low | ((r[4] & 7) << 3);
        switch (cartridge.mapper) {
            case 141: MAPChr2(i,(bank << 1) | (i & 1));break;                       // 8259A
            case 138: MAPChr2(i,bank);break;                                        // B
            case 139: MAPChr2(i,(bank << 2) | i);break;                             // C
            default: MAPChr1(i,low | ((i == 1) ? (r[4] & 1) << 4 : (i == 2) ? (r[4] & 2) << 3 : (i == 3) ? ((r[4] & 4) << 2) | ((r[6] & 1) << 3) : 0)); // D
        }
    }
    if (cartridge.mapper == 137) MAPChr4(1,-1);
    static const uint8_t names[4][4] = { { 0,1,0,1 },{ 0,0,1,1 },{ 0,1,1,1 },{ 0,0,0,0 } };
    int how = isSame ? 0 : (r[7] >> 1) & 3;
    if (cartridge.mapper == 137 && how < 2) how ^= 1;                               // (Its lines are the other way round.)
    for (int i = 0;i < 4;i++) MAPNames(i,names[how][i]);
}
static uint8_t chosen;
static void _Write8259(uint16_t address,uint8_t data) {
    if ((address & 0xC101) == 0x4100) chosen = data & 7;
    if ((address & 0xC101) == 0x4101) { regs[chosen] = data;_Map8259(); }
}
static void _Reset8259(void) { _Clear();chosen = 0;cartridge.hasFourScreens = false;_Map8259(); }

// *******************************************************************************************
//
//                                         The rest
//
// *******************************************************************************************

static struct { uint8_t p,r,s;bool isInverted,isCounting; } txc;                    // 132
static void _WriteLow132(uint16_t address,uint8_t data) {
    switch (address & 0xE103) {
        case 0x4100: txc.r = txc.isCounting ? (txc.r + 1) & 7 : txc.isInverted ? ~txc.p & 7 : txc.p;break;
        case 0x4101: txc.isInverted = data & 1;break;
        case 0x4102: txc.p = data & 7;txc.s = (data >> 3) & 1;break;
        case 0x4103: txc.isCounting = data & 1;break;
    }
}
static int _Read132(uint16_t address) { return ((address & 0xE100) == 0x4100) ? 0x40 | ((txc.s ^ txc.isInverted) << 3) | txc.r : -1; }
static void _Write132(uint16_t address,uint8_t data) { MAPPrg32((txc.r >> 2) & 1);MAPChr8(txc.r & 3); }
static void _Reset132(void) { _Clear();memset(&txc,0,sizeof(txc)); }

static void _Write147(uint16_t address,uint8_t data) {
    if ((address & 0x4103) == 0x4102) { MAPPrg32(((data >> 2) & 1) | ((data >> 6) & 2));MAPChr8((data >> 3) & 15); }
}

static void _Write244(uint16_t address,uint8_t data) {
    static const uint8_t prgs[4][4] = { { 0,1,2,3 },{ 3,2,1,0 },{ 0,2,1,3 },{ 3,1,2,0 } };
    static const uint8_t chrs[8][8] = {
        { 0,1,2,3,4,5,6,7 },{ 0,2,1,3,4,6,5,7 },{ 0,1,4,5,2,3,6,7 },{ 0,4,1,5,2,6,3,7 },
        { 0,4,2,6,1,5,3,7 },{ 0,2,4,6,1,3,5,7 },{ 7,6,5,4,3,2,1,0 },{ 7,6,5,4,3,2,1,0 }
    };
    if (data & 8) MAPChr8(chrs[(data >> 4) & 7][data & 7]); else MAPPrg32(prgs[(data >> 4) & 3][data & 3]);
}

static void _Map51(void) {                                                          // 11 in 1 Ball Games
    const int bank = regs[0],mode = regs[1];
    if (mode & 1) { MAPPrg32(bank);MAPLowPrg(0x23 | (bank << 2)); }
    else { MAPPrg16(0,(bank << 1) | (mode >> 1));MAPPrg16(1,(bank << 1) | 7);MAPLowPrg(0x2F | (bank << 2)); }
    _Side(mode == 3);
}
static void _WriteLow51(uint16_t address,uint8_t data) { if (address >= 0x6000) { regs[1] = ((data >> 3) & 2) | ((data >> 1) & 1);_Map51(); } }
static void _Write51(uint16_t address,uint8_t data) {
    regs[0] = data & 15;
    if (address & 0x4000) regs[1] = ((data >> 3) & 2) | (regs[1] & 1);
    _Map51();
}
static void _Reset51(void) { _Clear();regs[1] = 1;_Map51(); }

static void _Write167(uint16_t address,uint8_t data) {                              // Subor's computers : 166 is the same, with its halves the other way round
    regs[(address >> 13) & 3] = data;
    const int base = ((regs[0] ^ regs[1]) & 0x10) << 1,bank = (regs[2] ^ regs[3]) & 0x1F;
    const bool isOther = cartridge.mapper == 166;
    if (regs[1] & 8) { MAPPrg16(isOther ? 0 : 1,base | (bank & 0x1E));MAPPrg16(isOther ? 1 : 0,base | bank | 1); }
    else if (regs[1] & 4) { MAPPrg16(0,base | 0x1F);MAPPrg16(1,base | bank); }
    else { MAPPrg16(0,base | bank);MAPPrg16(1,isOther ? base | 7 : 0x20); }
}
static void _Reset167(void) { memset(regs,0,sizeof(regs));_Write167(0x8000,0); }

static void _WriteLow521(uint16_t address,uint8_t data) { if (address == 0x5020) MAPPrg16(0,data & 7); } // Korean Igo
static void _Reset521(void) { MAPPrg16(0,0);MAPPrg16(1,8); }

const MAPPER mappersCopies[] = {
    { 51,"11 in 1",_Reset51,_Write51,_WriteLow51,NULL,NULL,NULL },
    { 99,"VS. System",ARCReset99,NULL,NULL,NULL,NULL,NULL },
    { 123,"MMC3, H2288",_Reset123,_Write123,_WriteLow123,NULL,NULL,MMC3Wait },
    { 132,"TXC 22211",_Reset132,_Write132,_WriteLow132,_Read132,NULL,NULL },
    { 137,"Sachen 8259D",_Reset8259,NULL,_Write8259,NULL,NULL,NULL },
    { 138,"Sachen 8259B",_Reset8259,NULL,_Write8259,NULL,NULL,NULL },
    { 139,"Sachen 8259C",_Reset8259,NULL,_Write8259,NULL,NULL,NULL },
    { 141,"Sachen 8259A",_Reset8259,NULL,_Write8259,NULL,NULL,NULL },
    { 147,"Sachen 3018",_Clear,NULL,_Write147,NULL,NULL,NULL },
    { 166,"Subor",_Reset167,_Write167,NULL,NULL,NULL,NULL },
    { 167,"Subor",_Reset167,_Write167,NULL,NULL,NULL,NULL },
    { 215,"MMC3, SuperGame",_Reset215,_Write215,_WriteLow215,NULL,NULL,MMC3Wait },
    { 244,"C&E Decathlon",_Clear,_Write244,NULL,NULL,NULL,NULL },
    { 262,"MMC3, Street Heroes",_Reset262,MMC3Write,_WriteLow262,_Read262,NULL,MMC3Wait },
    { 263,"MMC3, KOF 97",MMC3Reset,_Write263,NULL,NULL,NULL,MMC3Wait },
    { 521,"Dreamtech 01",_Reset521,NULL,_WriteLow521,NULL,NULL,NULL },
    { 0,NULL,NULL,NULL,NULL,NULL,NULL,NULL }
};
