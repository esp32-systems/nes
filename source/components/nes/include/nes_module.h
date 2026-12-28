// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_module.h
//      Purpose :   The NES and Famicom, interface
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#ifndef RUNTIME
#include "sdkconfig.h"
#endif
#include <stdint.h>
#include <stdbool.h>
#include "cpu2a03.h"
#include "ppu2c02_module.h"

#define MCH_WIDTH       (256)
#define MCH_ROWS        (240)
#define MCH_MAX_SPEED   (16)
#define MCH_REGIONS     (3)
#define MCH_AUTOMATIC   (MCH_REGIONS)                                               // As the cartridge says

enum { REGION_NTSC,REGION_PAL,REGION_DENDY };

typedef struct {
    const char *name;
    int clock;                                                                      // The processor's cycles a second
    int cycleTime,dotTime;                                                          // A cycle of it and a dot, in the master clock's
    int lines,vblankLine;
    bool skips;                                                                     // Every other frame is a dot shorter
    int frameCycles10;                                                              // Cycles in a frame, times 10
} REGION;
extern const REGION regions[MCH_REGIONS];

typedef struct {                                                                    // A row to be drawn
    uint16_t row;
    int16_t crossX,crossY;                                                          // Where the gun points, or crossX is -1
    bool isWide;                                                                    // In wide : or pixels, and colours
    union { uint16_t wide[MCH_WIDTH];struct { uint8_t pixels[MCH_WIDTH];uint16_t colours[32]; }; };
} MCHLINE;

typedef struct {
    uint64_t cycles,busy;                                                           // The processor's, and microseconds
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, microseconds. -1 : not kept
} MCHSTATISTICS;

//      nes_machine.c
bool MCHInitialise(void);                                                           // false if there isn't enough memory
void MCHPower(void);                                                                // Turn it off, and on
void MCHReset(void);                                                                // The reset button
void MCHRunFrame(bool draw);
int64_t MCHClock(void);                                                             // Cycles since it was made
uint8_t MCHPeek(uint16_t address);                                                  // As the processor sees it, with no effects
void MCHPoke(uint16_t address,uint8_t data);
void MCHSetRegion(int region);                                                      // What is wanted : REGION_xxx or MCH_AUTOMATIC
int MCHGetRegion(void);
const REGION *MCHRegion(void);                                                      // What it is
int MCHFrameTime(void);                                                             // Microseconds
void MCHSetUnlimited(int on);                                                       // All the sprites in a line, not 8
int MCHGetUnlimited(void);
void MCHSyncPicture(void);                                                          // The picture chip gets to now
//      nes_cartridge.c
typedef struct {
    bool isIn;
    int mapper,submapper;
    int region;                                                                     // What it says that it is for
    uint8_t *prg,*chr,*wram;                                                        // chr is its ROM, or RAM if there is none
    int prgSize,chrSize,wramSize;
    uint8_t *chrRAM;                                                                // If it has both, this too
    int chrRAMSize;
    int savedSize;                                                                  // How much of wram has a battery
    bool isChrRAM,hasFourScreens,isVertical,isNES2;
    bool isArcade;                                                                  // For the VS. System
    uint32_t check;                                                                 // Of all but the header, CRC-32
} CARTRIDGE;
extern CARTRIDGE cartridge;
bool CARInitialise(void);
bool CARInsert(const char *name);                                                   // On the storage. Then turn it off and on
bool CARInsertData(const char *name,const uint8_t *data,int size);
const char *CARWhere(void);                                                         // Its name, or ""
const char *CARProblem(void);                                                       // Why it couldn't be
void CARUpdate(void);                                                               // Each frame : saves, when it has been quiet
bool CARSave(void);                                                                 // Now, if there is anything to save
//      nes_run.c
bool MCHUpdate(void);                                                               // Run a frame, if it is time for one
void MCHSetSpeed(int times);                                                        // 0 is flat out
int MCHGetSpeed(void);
void MCHSetTurbo(int on);                                                           // As fast as it can go, until it is turned off
int MCHGetTurbo(void);
void MCHPause(bool on);
bool MCHIsPaused(void);
void MCHRunFrames(uint32_t frames);                                                 // Then pause
uint32_t MCHFramesLeft(void);
void MCHDrawNextFrame(void);
MCHSTATISTICS *MCHGetStatistics(void);
//      nes_video.c
#define VID_SHAPES      (3)
#define VID_COLOURS     (512)                                                       // 64, with each of the 8 emphases
extern uint8_t nesPalette[VID_COLOURS][3];                                          // nes_palette.c
void VIDMakePalette(void);
void VIDMakeColours(void);
bool VIDInitialise(void);
bool VIDReady(void);                                                                // The last frame has all been drawn
void VIDFlush(void);                                                                // Wait until it has
void VIDRedraw(void);                                                               // All of the next
MCHLINE *VIDNextLine(void);                                                         // Fill this,
void VIDLine(void);                                                                 // then send it
void VIDSetShape(int shape);                                                        // Square pixels, or as wide as a television's
int VIDGetShape(void);
const char *VIDShapeName(int shape);
void VIDSetEdges(int hidden);                                                       // Hide the 8 rows at the top and bottom
int VIDGetEdges(void);
bool VIDWhere(int x,int y,int *column,int *row);                                    // What is at a place on the display
//      nes_sound.c
bool AUDInitialise(int sampleRate);
void AUDReset(bool isPower,uint32_t now);                                           // Times are the processor's cycles
void AUDWrite(int address,uint8_t data,uint32_t now);                               // A register, or AUD_xxx
void AUDAdvance(uint32_t now);                                                      // It can go as far as this
void AUDCatchUp(void);                                                              // Wait until it has
void AUDFill(int16_t *stereo,int frames);
int AUDTake(int16_t *stereo,int most);                                              // All there is, for -samples
void AUDSetExtra(int on);                                                           // The cartridge's own sound
int AUDGetExtra(void);
//      nes_pads.c
enum { PAD_A = 1,PAD_B = 2,PAD_SELECT = 4,PAD_START = 8,PAD_UP = 16,PAD_DOWN = 32,PAD_LEFT = 64,PAD_RIGHT = 128 };
#define PAD_LAYOUTS     (3)
#define PAD_PLAYERS     (4)
void PADReset(void);
void PADUpdate(void);                                                               // Once a frame
void PADWrite(uint8_t data);                                                        // $4016
uint8_t PADRead(int port,uint32_t now);
void PADSetGamepad(int n,uint8_t buttons);                                          // From a gamepad : PAD_xxx
void PADHold(int n,uint8_t buttons);                                                // From control.py, and -press
void PADSetKeys(int layout);                                                        // Whose the keys are
int PADGetKeys(void);
const char *PADKeysName(int layout);
void PADSetFour(int on);                                                            // The adapter for four players
int PADGetFour(void);
enum { PAD_GUN_NONE,PAD_GUN_AUTO,PAD_GUN_CROSS,PAD_GUNS };                          // Not used, a cross if the game reads it, always a cross
void PADSetGun(int mode);                                                           // The light gun can be used, with the mouse
int PADGetGun(void);
void PADAim(int x,int y,bool isPulled);                                             // The gun : a pixel, or x is -1. From control.py too
bool PADIsGunUsed(void);                                                            // It has been, for this cartridge
void PADCross(int16_t *x,int16_t *y);
void PADSeeLine(int row);                                                           // ppu.pixels has a row : whether the gun sees it
//      nes_mapper.c
const char *MAPName(int mapper);                                                    // NULL if it isn't one that works
bool CARCorrect(CARTRIDGE *c,uint32_t check);                                       // Put right a header that is known to be wrong
void MAPLines(int n,char *buffer);                                                  // For the debugger : its banks
