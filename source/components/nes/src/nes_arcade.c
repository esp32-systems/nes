// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_arcade.c
//      Purpose :   Nintendo's VS. System : its coins, switches, colours, and the banks of its plain board
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      An arcade machine with a NES in it. Its pads are read as the NES's are, and the other bits of the same reads are :
//
//          $4016   Bits 3, 4 : switches 1, 2. 5, 6 : the coin slots
//          $4017   Bits 2-7 : switches 3-8
//
//      Bit 2 written to $4016 chooses the first 8K of the program and the patterns, if the board has nothing else to (mapper 99).
//
//      Its picture chip has red, green and blue outputs, and all but one kind have the colours in an order of their own, so that a
//      game's ROMs wouldn't be right in another's machine. Nothing in a file says which, so known[] does.
//
//      Select puts a coin in. It is short, as a slot's switch is : some take one that is held down as a fault.
//

#include "nes_mapper.h"

#define COIN_FRAMES     (4)
#define VOLUME(n)       (((n) * 255 + 3) / 7)                                       // From 0-7

#define DOUBLE          (99)                                                        // It has two of everything, and can't be used here

static const struct { uint32_t check;uint8_t palette,switches; } known[] = {        // The palette is 0, or which 2C04
    { 0xD699AE69,DOUBLE,0 },                      // Balloon Fight
    { 0xF11649E5,DOUBLE,0 },                      // Baseball
    { 0x9768E5E0,0,0 },                       // Stroke & Match Golf
    { 0x01B07343,DOUBLE,0 },                      // Wrecking Crew
    { 0xFFBEF374,2,0 },                       // Castlevania
    { 0x74F713B4,3,0 },                       // The Goonies
    { 0x52C501D0,3,0 },                       // TKO Boxing
    { 0,0,0 }
};

static const uint16_t ordered[64] = {                                               // Red, green and blue, a digit of 0-7 each
    0333,0014,0006,0326,0403,0503,0510,0420,0320,0120,0031,0040,0022,0111,0003,0020,
    0555,0036,0027,0407,0507,0704,0700,0630,0430,0140,0040,0053,0044,0222,0200,0310,
    0777,0357,0447,0637,0707,0737,0740,0750,0660,0360,0070,0276,0077,0444,0000,0000,
    0777,0567,0657,0757,0747,0755,0764,0770,0773,0572,0473,0276,0467,0666,0653,0760
};
static const uint8_t orders[4][64] = {                                              // Which of those, in the 2C04-0001 to 0004
    {
        0x35,0x23,0x16,0x22,0x1C,0x09,0x1D,0x15,0x20,0x00,0x27,0x05,0x04,0x28,0x08,0x20,
        0x21,0x3E,0x1F,0x29,0x3C,0x32,0x36,0x12,0x3F,0x2B,0x2E,0x1E,0x3D,0x2D,0x24,0x01,
        0x0E,0x31,0x33,0x2A,0x2C,0x0C,0x1B,0x14,0x2E,0x07,0x34,0x06,0x13,0x02,0x26,0x2E,
        0x2E,0x19,0x10,0x0A,0x39,0x03,0x37,0x17,0x0F,0x11,0x0B,0x0D,0x38,0x25,0x18,0x3A
    },
    {
        0x2E,0x27,0x18,0x39,0x3A,0x25,0x1C,0x31,0x16,0x13,0x38,0x34,0x20,0x23,0x3C,0x0B,
        0x0F,0x21,0x06,0x3D,0x1B,0x29,0x1E,0x22,0x1D,0x24,0x0E,0x2B,0x32,0x08,0x2E,0x03,
        0x04,0x36,0x26,0x33,0x11,0x1F,0x10,0x02,0x14,0x3F,0x00,0x09,0x12,0x2E,0x28,0x20,
        0x3E,0x0D,0x2A,0x17,0x0C,0x01,0x15,0x19,0x2E,0x2C,0x07,0x37,0x35,0x05,0x0A,0x2D
    },
    {
        0x14,0x25,0x3A,0x10,0x0B,0x20,0x31,0x09,0x01,0x2E,0x36,0x08,0x15,0x3D,0x3E,0x3C,
        0x22,0x1C,0x05,0x12,0x19,0x18,0x17,0x1B,0x00,0x03,0x2E,0x02,0x16,0x06,0x34,0x35,
        0x23,0x0F,0x0E,0x37,0x0D,0x27,0x26,0x20,0x29,0x04,0x21,0x24,0x11,0x2D,0x2E,0x1F,
        0x2C,0x1E,0x39,0x33,0x07,0x2A,0x28,0x1D,0x0A,0x2E,0x32,0x38,0x13,0x2B,0x3F,0x0C
    },
    {
        0x18,0x03,0x1C,0x28,0x2E,0x35,0x01,0x17,0x10,0x1F,0x2A,0x0E,0x36,0x37,0x0B,0x39,
        0x25,0x1E,0x12,0x34,0x2E,0x1D,0x06,0x26,0x3E,0x1B,0x22,0x19,0x04,0x2E,0x3A,0x21,
        0x05,0x0A,0x07,0x02,0x13,0x14,0x00,0x15,0x0C,0x3D,0x11,0x0F,0x0D,0x38,0x2D,0x24,
        0x33,0x20,0x08,0x16,0x3F,0x2B,0x20,0x3C,0x2E,0x27,0x23,0x31,0x29,0x32,0x2C,0x09
    }
};

static int palette,switches,coinFrames;
static bool wasSelect;
static int asked;                                                                   // How far through TKO Boxing's answers

/**
 * @brief      Is it for this ? A header should say so, but few do.
 */
bool ARCIs(const CARTRIDGE *c) {
    for (int i = 0;known[i].check != 0;i++) if (known[i].check == c->check) return true;
    return c->isArcade || c->mapper == 99 || c->mapper == 151;
}

bool ARCIsDouble(uint32_t check) {
    for (int i = 0;known[i].check != 0;i++) if (known[i].check == check) return known[i].palette == DOUBLE;
    return false;
}

void ARCReset(void) {
    palette = switches = coinFrames = asked = 0;wasSelect = true;
    for (int i = 0;known[i].check != 0;i++) if (known[i].check == cartridge.check) {
        palette = known[i].palette;switches = known[i].switches;
    }
}

/**
 * @brief      The pads, at the start of a frame
 */
void ARCUpdate(const uint8_t *pads) {
    const bool isSelect = (pads[0] & PAD_SELECT) != 0;
    if (isSelect && !wasSelect) coinFrames = COIN_FRAMES; else if (coinFrames > 0) coinFrames--;
    wasSelect = isSelect;
}

/**
 * @brief      What is read, with the pad's bit in it
 */
uint8_t ARCRead(int port,uint8_t data) {
    if (port == 1) return (data & 3) | (switches & 0xFC);
    return (data & 3) | ((switches & 3) << 3) | ((coinFrames > 0) ? 0x20 : 0);
}

void ARCWrite(uint8_t data) {
    if (cartridge.mapper != 99) return;
    const int bank = (data >> 2) & 1;
    if (cartridge.prgSize > 0x8000) MAPPrg8(0,bank * 4);
    MAPChr8(bank);
}

/**
 * @brief      TKO Boxing has a chip with the answers to a list in its program. It asks at $5E01, and $5E00 begins again.
 */
int ARCRead206(uint16_t address) {
    static const uint8_t answers[32] = {
        0xFF,0xBF,0xB7,0x97,0x97,0x17,0x57,0x4F,0x6F,0x6B,0xEB,0xA9,0xB1,0x90,0x94,0x14,
        0x56,0x4E,0x6F,0x6B,0xEB,0xA9,0xB1,0x90,0xD4,0x5C,0x3E,0x26,0x87,0x83,0x13,0x00
    };
    if (!cartridge.isArcade) return -1;
    if (address == 0x5E00) { asked = 0;return 0; }
    return (address == 0x5E01) ? answers[asked++ & 31] : -1;
}

void ARCReset99(void) { MAPPrg32(0);MAPChr8(0);MAPLowRAM(0,true); }

/**
 * @brief      Its colours. Emphasis is a colour's output at its full.
 */
void ARCMakePalette(uint8_t (*to)[3]) {
    for (int n = 0;n < VID_COLOURS;n++) {
        const int c = ordered[(palette == 0) ? n & 63 : orders[palette - 1][n & 63]];
        for (int i = 0;i < 3;i++) to[n][i] = (n & (64 << i)) ? 255 : VOLUME((c >> (6 - i * 3)) & 7);
    }
}
