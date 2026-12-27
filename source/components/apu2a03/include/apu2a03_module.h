// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      apu2a03_module.h
//      Purpose :   The sound in Ricoh's 2A03 and 2A07, interface
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is in two parts, as the processor and the sound are on different cores of the board. apu_timing.c is what the processor sees :
//      the length counters, the two interrupts, and when the samples' DMA is. apu_sound.c makes the sound, and is given what
//      is written, with its time. All times are the processor's cycles.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

//      apu_timing.c
typedef struct {
    uint16_t address,left;                                                          // The next byte of the sample, and how many
    uint8_t control,start,length;                                                   // $4010, $4012, $4013
    bool isFull;                                                                    // There is a byte waiting to be played
    uint8_t buffer;
} APUSAMPLE;

void APTReset(bool isPower,bool isPAL,uint32_t now);
uint8_t APTRead(uint32_t now);                                                      // $4015
uint8_t APTPeek(uint32_t now);
void APTWrite(int reg,uint8_t data,uint32_t now);                                   // $4000-$4017
void APTRun(uint32_t now);                                                          // Up to a time
uint16_t APTSampleAddress(void);                                                    // Where the DMA reads,
void APTSampleRead(uint8_t data,uint32_t now);                                      // and what it read
const APUSAMPLE *APTSample(void);
//
//      The machine must have these.
//
void APTSetIRQ(uint32_t at,bool isOn);                                              // The interrupt line goes low then, or won't
void APTSetDMA(uint32_t at,bool isOn);                                              // It wants a byte then
void APTSend(int reg,uint8_t data,uint32_t now);                                    // For the sound : a register, or APU_SAMPLE
#define APU_SAMPLE      (0x18)                                                      // The next 8 bits of the sample begin

//      apu_sound.c
enum { APU_PULSE1,APU_PULSE2,APU_TRIANGLE,APU_NOISE,APU_DMC,APU_CHANNELS };
void APUReset(bool isPower,bool isPAL);
void APUWrite(int reg,uint8_t data);
int APUNext(void);                                                                  // Cycles until its counters change what is heard
int APUMix(int cycles);                                                             // Go on this many, of at most APUNext(). The level, 0 to 32767
#define APU_MOST_CYCLES (32)
void APUSetMuted(int channels);                                                     // A bit for each

extern const uint8_t apuLengths[32];
