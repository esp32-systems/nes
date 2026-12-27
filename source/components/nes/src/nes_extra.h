// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_extra.h
//      Purpose :   The sound that some cartridges have
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

//
//      Addresses for AUDWrite() : the chip, and its register
//
#define AUD_CHIP        (0x100)                                                     // Which it has : EXT_xxx
#define AUD_VRC6        (0x200)                                                     // 0-2, 4-6 the pulses, 8-10 the other, 3 all of them
#define AUD_VRC7        (0x300)                                                     // An OPLL's
#define AUD_MMC5        (0x400)                                                     // $5000 to $5015
#define AUD_NAMCO       (0x500)                                                     // Its 128 bytes
#define AUD_SUNSOFT     (0x600)                                                     // An AY-3-8910's

enum { EXT_NONE,EXT_VRC6,EXT_VRC7,EXT_MMC5,EXT_NAMCO,EXT_SUNSOFT };

void EXTReset(int chip,int clock);                                                  // The processor's clock
void EXTWrite(int address,uint8_t data);
int EXTMix(int cycles);                                                             // Go on this many. What to add to the level
