// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_mapper.c
//      Purpose :   Changing a cartridge's banks, and finding its mapper
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A bank is only a pointer. If the picture's change, the picture chip is brought up to now first, so that what it has
//      done of the line has the old ones.
//

#include <string.h>
#include "nes_mapper.h"

const MAPPER *mapper = NULL;

static const MAPPER *const tables[] = { mappersNintendo,mappersFamicom,mappersSimple,mappersOther,mappersMMC5,mappersCopies };
static bool hasSprites = false;                                                     // They have their own banks

static const MAPPER *_Find(int number) {
    for (int t = 0;t < (int)(sizeof(tables) / sizeof(tables[0]));t++)
        for (const MAPPER *m = tables[t];m->name != NULL;m++) if (m->number == number) return m;
    return NULL;
}

const char *MAPName(int number) { const MAPPER *m = _Find(number);return (m == NULL) ? NULL : m->name; }

int MAPPrgBanks(void) { return cartridge.prgSize >> 13; }
int MAPChrBanks(void) { return cartridge.chrSize >> 10; }

static inline int _Round(int bank,int banks) {                                      // (Usually a power of 2)
    if (bank >= 0 && bank < banks) return bank;
    bank %= banks;
    return (bank < 0) ? bank + banks : bank;
}

// *******************************************************************************************
//
//                                         The processor's
//
// *******************************************************************************************

static void KEEPINRAM(_Set8)(int page,const uint8_t *from,uint8_t *to) {            // page is of 2K. The pointers are to be added to an address
    for (int i = 0;i < 4;i++) {
        mchRead[page + i] = (from == NULL) ? NULL : MCHBias(from,page * 0x800);
        mchWrite[page + i] = (to == NULL) ? NULL : MCHBias(to,page * 0x800);
    }
}

void KEEPINRAM(MAPPrg8)(int slot,int bank) { _Set8(16 + slot * 4,cartridge.prg + _Round(bank,cartridge.prgSize >> 13) * 0x2000,NULL); }
void KEEPINRAM(MAPPrg16)(int slot,int bank) { MAPPrg8(slot * 2,bank * 2);MAPPrg8(slot * 2 + 1,bank * 2 + 1); }
void KEEPINRAM(MAPPrg32)(int bank) { for (int i = 0;i < 4;i++) MAPPrg8(i,bank * 4 + i); }
void MAPLowPrg(int bank) { _Set8(12,cartridge.prg + _Round(bank,cartridge.prgSize >> 13) * 0x2000,NULL); }
void MAPLowNone(void) { _Set8(12,NULL,NULL); }

/**
 * @brief      RAM at $6000. (CARUpdate() finds out by itself whether it has changed.)
 */
void MAPLowRAM(int bank,bool isWritten) {
    if (cartridge.wramSize == 0) { MAPLowNone();return; }
    uint8_t *p = cartridge.wram + _Round(bank,(cartridge.wramSize + 0x1FFF) >> 13) * 0x2000;
    _Set8(12,p,isWritten ? p : NULL);
}

// *******************************************************************************************
//
//                                          The picture's
//
// *******************************************************************************************

static void KEEPINRAM(_SetChr)(int slot,const uint8_t *from,uint8_t *to) {
    if (ppu.chr[slot] != from) MCHSyncPicture();
    ppu.chr[slot] = from;ppu.chrWrite[slot] = to;
    if (!hasSprites) ppu.chrSprites[slot] = from;
}

void KEEPINRAM(MAPChr1)(int slot,int bank) {
    uint8_t *p = cartridge.chr + _Round(bank,cartridge.chrSize >> 10) * 0x400;
    _SetChr(slot,p,cartridge.isChrRAM ? p : NULL);
}
void MAPChr2(int slot,int bank) { for (int i = 0;i < 2;i++) MAPChr1(slot * 2 + i,bank * 2 + i); }
void MAPChr4(int slot,int bank) { for (int i = 0;i < 4;i++) MAPChr1(slot * 4 + i,bank * 4 + i); }
void MAPChr8(int bank) { for (int i = 0;i < 8;i++) MAPChr1(i,bank * 8 + i); }

void MAPChrRAM1(int slot,int bank) {
    if (cartridge.chrRAMSize == 0) { MAPChr1(slot,bank);return; }
    uint8_t *p = cartridge.chrRAM + _Round(bank,cartridge.chrRAMSize >> 10) * 0x400;
    _SetChr(slot,p,p);
}

void MAPChrNames(int slot,int page) { uint8_t *p = mchNames + (page & 1) * 0x400;_SetChr(slot,p,p); }

void MAPSprites1(int slot,int bank) {
    const uint8_t *p = cartridge.chr + _Round(bank,cartridge.chrSize >> 10) * 0x400;
    if (ppu.chrSprites[slot] != p) MCHSyncPicture();
    hasSprites = true;
    ppu.chrSprites[slot] = p;
}

void KEEPINRAM(MAPNamesAt)(int slot,const uint8_t *from,uint8_t *to) {
    if (ppu.nt[slot] == from && ppu.ntWrite[slot] == to) return;
    MCHSyncPicture();
    ppu.nt[slot] = from;ppu.ntWrite[slot] = to;
}
void KEEPINRAM(MAPNames)(int slot,int page) { MAPNamesAt(slot,mchNames + (page & 3) * 0x400,mchNames + (page & 3) * 0x400); }

void KEEPINRAM(MAPMirror)(int how) {
    static const uint8_t pages[5][4] = { { 0,1,0,1 },{ 0,0,1,1 },{ 0,0,0,0 },{ 1,1,1,1 },{ 0,1,2,3 } };
    if (cartridge.hasFourScreens) how = MIRROR_FOUR;
    for (int i = 0;i < 4;i++) MAPNames(i,pages[how][i]);
}

// *******************************************************************************************
//
//                                       A counter of cycles
//
// *******************************************************************************************

int32_t KEEPINRAM(CYCGet)(const CYCLES *c) { return c->isOn ? c->left - (int32_t)(a03.cycle - c->from) : c->left; }

void KEEPINRAM(CYCSet)(CYCLES *c,int32_t left,bool isOn) {
    c->from = a03.cycle;c->left = left;c->isOn = isOn;
    mapEventAt = a03.cycle + (isOn ? left : A03_FAR);
    MCHPlan();
}

// *******************************************************************************************
//
//                                       Turning it on
//
// *******************************************************************************************

void MAPReset(void) {
    mapper = _Find(cartridge.mapper);
    if (mapper == NULL) mapper = _Find(0);
    hasSprites = false;
    ppu.high = NULL;ppu.fetched = NULL;ppu.replace = NULL;ppu.lineStarts = NULL;
    mapEventAt = a03.cycle + A03_FAR;
    MCHMapperIRQ(0,false);
    for (int i = 8;i < 12;i++) { mchRead[i] = NULL;mchWrite[i] = NULL; }
    MAPLowRAM(0,true);
    MAPPrg16(0,0);MAPPrg16(1,-1);
    MAPChr8(0);
    MAPMirror(cartridge.isVertical ? MIRROR_VERTICAL : MIRROR_HORIZONTAL);
    if (mapper->reset != NULL) mapper->reset();
    MCHPlan();
}

static int _Bank(int page) {                                                        // Which 8K of its ROM is there, or -1
    if (mchRead[page] == NULL) return -1;
    const int at = mchRead[page] + page * 0x800 - cartridge.prg;
    return (at >= 0 && at < cartridge.prgSize) ? at >> 13 : -1;
}

void MAPLines(int n,char *buffer) {                                                 // A name, a tab, and at most 13 characters
    if (n == 0) { sprintf(buffer,"PRG\t%02X %02X %02X %02X",_Bank(16) & 0xFF,_Bank(20) & 0xFF,_Bank(24) & 0xFF,_Bank(28) & 0xFF);return; }
    if (n > 2) return;
    buffer += sprintf(buffer,"C%d\t",(n - 1) * 4);                                   // The patterns' 1Ks, 0 to 3 or 4 to 7
    for (int i = 0;i < 4;i++) {
        const long at = ppu.chr[(n - 1) * 4 + i] - cartridge.chr;                   // (More than 256 : the low part)
        buffer += (at >= 0 && at < cartridge.chrSize) ? sprintf(buffer,"%02X ",(int)(at >> 10) & 0xFF) : sprintf(buffer,"-- ");
    }
}
