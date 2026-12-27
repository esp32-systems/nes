// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_mmc5.c
//      Purpose :   MMC5, Nintendo's largest mapper
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It has 1K of memory of its own that can be a name table, or give each tile its own bank and colours, or be a second picture
//      at one side. It knows which line is being drawn from what the picture chip reads ; here, that is told to it (_LineStarts()), and
//      the processor is stopped at the line that will interrupt.
//

#include <string.h>
#include "nes_mapper.h"
#include "nes_extra.h"

static struct {
    uint8_t prgMode,chrMode,protect[2],exMode,names,fillTile,fillColour,prg[5],high,split,splitScroll,splitBank;
    uint16_t chr[12];
    uint8_t a,b;                                                                    // To be multiplied
    uint8_t target,counter;
    bool isEnabled,isPending,inFrame,isTall,wasLastBack;
    uint8_t status;                                                                 // $5015
} m;
static uint8_t ex[0x400],fill[0x400];
static const uint8_t none[0x400];

static void _MapPrg(void) {
    const bool canWrite = m.protect[0] == 2 && m.protect[1] == 1;
    MAPLowRAM(m.prg[0] & 7,canWrite);
    for (int slot = 0;slot < 4;slot++) {
        static const uint8_t which[4][4] = { { 4,4,4,4 },{ 2,2,4,4 },{ 2,2,3,4 },{ 1,2,3,4 } },sizes[4][4] = { { 4,4,4,4 },{ 2,2,2,2 },{ 2,2,1,1 },{ 1,1,1,1 } };
        const int r = which[m.prgMode][slot],size = sizes[m.prgMode][slot];
        const int bank = (m.prg[r] & 0x7F & ~(size - 1)) | (slot & (size - 1));
        if (r == 4 || (m.prg[r] & 0x80)) MAPPrg8(slot,bank);
        else if (cartridge.wramSize > 0) {
            uint8_t *p = MCHBias(cartridge.wram + ((bank & 7) * 0x2000) % ((cartridge.wramSize + 0x1FFF) & ~0x1FFF),0x8000 + slot * 0x2000);
            for (int i = 0;i < 4;i++) { mchRead[16 + slot * 4 + i] = p;mchWrite[16 + slot * 4 + i] = canWrite ? p : NULL; }
        }
    }
}

/**
 * @brief      With tall sprites they have registers 0 to 7, and the background 8 to 11, twice. Otherwise both have the first.
 */
static void _MapChr(void) {
    const int size = 8 >> m.chrMode;
    m.isTall = (ppu.ctrl & PPU_CTRL_TALL) != 0;
    for (int i = 0;i < 8;i++) {
        const int last = i | (size - 1);                                            // The register that has it is the last of its size
        MAPSprites1(i,m.chr[last] * size + (i & (size - 1)));
        MAPChr1(i,(m.isTall ? m.chr[8 + (last & 3)] : m.chr[last]) * size + (i & (size - 1)));
    }
}

static void _MapNames(void) {
    memset(fill,m.fillTile,0x3C0);memset(fill + 0x3C0,m.fillColour * 0x55,0x40);
    for (int i = 0;i < 4;i++) switch ((m.names >> (i * 2)) & 3) {
        case 0: MAPNames(i,0);break;
        case 1: MAPNames(i,1);break;
        case 2: if (m.exMode < 2) MAPNamesAt(i,ex,ex); else MAPNamesAt(i,none,NULL);break;
        case 3: MAPNamesAt(i,fill,NULL);break;
    }
}

/**
 * @brief      The background's tiles, if they aren't only what the name table says.
 */
static void KEEPINRAM(_Replace)(uint32_t v,int slot,uint8_t *attribute,uint8_t *pattern) {
    const int size = cartridge.chrSize;
    if ((m.split & 0x80) && m.exMode < 2 && ((m.split & 0x40) ? slot >= (m.split & 0x1F) : slot < (m.split & 0x1F))) {
        int y = (slot < 2) ? ((ppu.line >= PPU_ROWS) ? 0 : ppu.line + 1) : ppu.line; // The first two are read in the line before.
        y = (y + m.splitScroll) % PPU_ROWS;
        const int column = slot & 31;
        const uint32_t name = ex[(y >> 3) * 32 + column];
        *attribute = ex[0x3C0 + (y >> 5) * 8 + (column >> 2)] >> (((y >> 2) & 4) | (column & 2));
        const uint8_t *p = cartridge.chr + (m.splitBank * 0x1000 + name * 16 + (y & 7)) % size;
        pattern[0] = p[0];pattern[1] = p[8];
        return;
    }
    const uint32_t name = ppu.nt[(v >> 10) & 3][v & 0x3FF];
    const uint8_t *p;
    if (m.exMode == 1) {
        const uint8_t e = ex[v & 0x3FF];
        *attribute = e >> 6;
        p = cartridge.chr + ((((m.high << 6) | (e & 0x3F)) * 0x1000) + name * 16 + (v >> 12)) % size;
    } else p = ppu.chr[((ppu.ctrl & PPU_CTRL_BACK) ? 4 : 0) + (name >> 6)] + ((name & 0x3F) << 4) + (v >> 12);
    pattern[0] = p[0];pattern[1] = p[8];
}
static void _SetReplace(void) { MCHSyncPicture();ppu.replace = (m.exMode == 1 || ((m.split & 0x80) && m.exMode < 2)) ? _Replace : NULL; }

/**
 * @brief      When the processor must next stop for the picture chip to get to a line.
 */
static void _Plan(void) {
    int ahead;
    if (!m.isEnabled || m.target == 0) { mapEventAt = a03.cycle + A03_FAR;MCHPlan();return; }
    if (m.inFrame && m.target > m.counter) ahead = m.target - m.counter;
    else if (!m.inFrame && ppu.line < PPU_ROWS) ahead = 1;                          // It may be turned on
    else ahead = ppu.lines - ppu.line;
    mapEventAt = MCHCycleOf(PPUTimeOf(ppu.line + ahead,2));
    MCHPlan();
}
static void _Event(void) { MCHSyncPicture();if (A03_PASSED(a03.cycle,mapEventAt)) _Plan(); }

static void _LineStarts(int line,bool isShown) {
    if (m.isTall != ((ppu.ctrl & PPU_CTRL_TALL) != 0)) _MapChr();
    if (!isShown || line >= PPU_ROWS) { if (m.inFrame) { m.inFrame = false;m.isPending = false;MCHMapperIRQ(0,false);_Plan(); } return; }
    if (!m.inFrame) { m.inFrame = true;m.counter = 0;m.isPending = false;MCHMapperIRQ(0,false); }
    else if (++m.counter == m.target) {
        m.isPending = true;
        if (m.isEnabled) MCHMapperIRQ(MCHCycleOf(ppu.at + 4 * ppu.dotTime),true);
    } else return;
    _Plan();
}

static void _WriteLow(uint16_t address,uint8_t data) {
    if (address >= 0x5C00) {
        if (address >= 0x6000 || m.exMode == 3) return;
        MCHSyncPicture();
        ex[address & 0x3FF] = (m.exMode == 2 || m.inFrame) ? data : 0;
        return;
    }
    if (address < 0x5000) return;
    if (address < 0x5016) { if (address == 0x5015) m.status = data & 3;AUDWrite(AUD_MMC5 | (address & 0x1F),data,a03.cycle);return; }
    if (address >= 0x5113 && address < 0x5118) { m.prg[address - 0x5113] = data;_MapPrg();return; }
    if (address >= 0x5120 && address < 0x512C) { m.chr[address - 0x5120] = data | (m.high << 8);_MapChr();return; }
    switch (address) {
        case 0x5100: m.prgMode = data & 3;_MapPrg();break;
        case 0x5101: m.chrMode = data & 3;_MapChr();break;
        case 0x5102: case 0x5103: m.protect[address & 1] = data & 3;_MapPrg();break;
        case 0x5104: m.exMode = data & 3;_MapNames();_SetReplace();break;
        case 0x5105: m.names = data;_MapNames();break;
        case 0x5106: MCHSyncPicture();m.fillTile = data;_MapNames();break;
        case 0x5107: MCHSyncPicture();m.fillColour = data & 3;_MapNames();break;
        case 0x5130: MCHSyncPicture();m.high = data & 3;break;
        case 0x5200: m.split = data;_SetReplace();break;
        case 0x5201: MCHSyncPicture();m.splitScroll = data;break;
        case 0x5202: MCHSyncPicture();m.splitBank = data;break;
        case 0x5203: MCHSyncPicture();m.target = data;_Plan();break;
        case 0x5204:
            MCHSyncPicture();m.isEnabled = (data & 0x80) != 0;
            MCHMapperIRQ(a03.cycle,m.isEnabled && m.isPending);_Plan();
            break;
        case 0x5205: m.a = data;break;
        case 0x5206: m.b = data;break;
    }
}

static int _ReadLow(uint16_t address) {
    if (address >= 0x5C00 && address < 0x6000) return (m.exMode >= 2) ? ex[address & 0x3FF] : -1;
    switch (address) {
        case 0x5015: return m.status;
        case 0x5204: {
            MCHSyncPicture();
            const int data = (m.isPending ? 0x80 : 0) | (m.inFrame ? 0x40 : 0);
            m.isPending = false;MCHMapperIRQ(0,false);
            return data;
        }
        case 0x5205: return (m.a * m.b) & 0xFF;
        case 0x5206: return (m.a * m.b) >> 8;
    }
    return -1;
}

static void _Reset(void) {
    memset(&m,0,sizeof(m));memset(ex,0,sizeof(ex));
    m.prgMode = m.chrMode = 3;m.prg[4] = m.prg[1] = m.prg[2] = m.prg[3] = 0xFF;m.a = m.b = 0xFF;
    for (int i = 0;i < 12;i++) m.chr[i] = i;
    ppu.lineStarts = _LineStarts;
    AUDWrite(AUD_CHIP,EXT_MMC5,a03.cycle);
    _MapPrg();_MapChr();_MapNames();
}

const MAPPER mappersMMC5[] = {
    { 5,"MMC5",_Reset,NULL,_WriteLow,_ReadLow,_Event,NULL },
    { 0,NULL,NULL,NULL,NULL,NULL,NULL,NULL }
};
