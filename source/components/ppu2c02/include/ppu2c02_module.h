// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ppu2c02_module.h
//      Purpose :   Ricoh 2C02 and 2C07 picture chips, interface
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Its time is the master clock's, in 32 bits, which goes round every 200 seconds. (4 of them are a dot, or 5 if it is PAL.)
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define PPU_WIDTH       (256)
#define PPU_ROWS        (240)
#define PPU_DOTS        (341)
#define PPU_SLOTS       (64)                                                        // Sprites a line can have, if there is no limit

#define PPU_CTRL_NMI    (0x80)                                                      // ppu.ctrl
#define PPU_CTRL_TALL   (0x20)
#define PPU_CTRL_BACK   (0x10)
#define PPU_CTRL_SPRITE (0x08)
#define PPU_MASK_SHOWN  (0x18)                                                      // ppu.mask : either of the two

typedef struct {
    //
    //      The cartridge decides these. Each is 1K, and chrWrite and ntWrite are NULL if it is a ROM
    //
    const uint8_t *chr[8],*chrSprites[8];
    uint8_t *chrWrite[8];
    const uint8_t *nt[4];
    uint8_t *ntWrite[4];
    //
    //      The cartridge may look at what is read. NULL if it doesn't
    //
    void (*high)(uint32_t from,uint32_t to);                                        // Address line 12 was high from one time to the other
    void (*fetched)(uint32_t address);                                              // The second half of a pattern was read
    void (*replace)(uint32_t v,int slot,uint8_t *attribute,uint8_t *pattern);       // The background's : other than what is there
    void (*lineStarts)(int line,bool isShown);                                      // Any line, and whether it is reading for the picture

    uint32_t at;                                                                    // When the next dot starts
    int line,dot;                                                                   // Which it is
    int dotTime;                                                                    // How long one is
    int lines,vblankLine;                                                           // In a frame
    bool skips;                                                                     // Every other frame is a dot shorter
    bool isOdd;
    bool vblank,isSuppressed;                                                       // The flag, and that it won't be set this time
    bool hit,overflow;
    uint8_t ctrl,mask,oamAddress,latch,buffer,fineX;
    bool isSecond;                                                                  // The next write to $2005 or $2006
    uint32_t v,t;
    uint8_t palette[32],oam[256];

    bool isDrawn;                                                                   // This frame's pixels are wanted
    bool isUnlimited;                                                               // More than 8 sprites in a line
    bool isPAL;                                                                     // Its red and green emphasis are the other way round
    //
    //      The line : pixels are numbers of colours (0-31), and colours what those are. If a colour changed in the line, wide has
    //      the colours themselves. A colour has its emphasis in bits 6 to 8.
    //
    uint8_t pixels[PPU_WIDTH];
    uint16_t colours[32];
    uint16_t wide[PPU_WIDTH];
    bool isWide;
} PPUSTATE;

extern PPUSTATE ppu;

void PPUPower(void);                                                                // Everything
void PPUReset(void);                                                                // The reset button
void PPURun(uint32_t until);                                                        // Bring it up to a time
uint8_t PPURead(int reg,uint32_t now);                                              // It must have been brought up to it. now is for what stays on its bus
void PPUWrite(int reg,uint8_t data,uint32_t now);
uint32_t PPUTimeOf(int line,int dot);                                               // When that will start, in this frame (if none is skipped)
uint8_t PPUPeek(uint32_t address);                                                  // Its memory, with no effects
void PPUPoke(uint32_t address,uint8_t data);

void PPUShowLine(int line);                                                         // The machine must have it : a line is complete
