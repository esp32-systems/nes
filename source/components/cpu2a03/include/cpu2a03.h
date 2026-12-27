// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu2a03.h
//      Purpose :   Ricoh 2A03's processor (a 6502 without decimal mode), interface
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The core is a03_execute.h. Every time is a cycle's number, in 32 bits, so they go round every 40 minutes. Two are compared
//      by their difference, which is right if they are less than 20 minutes apart : A03_FAR is what is so far away that it is never.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define A03_FAR             (0x3FFFFFFF)
#define A03_PASSED(now,at)  ((int32_t)((uint32_t)(now) - (uint32_t)(at)) >= 0)

typedef struct {
    uint32_t cycle;                                                                 // The one that this access is in, or the next
    uint32_t attention;                                                             // The core looks at what follows after this
    uint32_t dmaAt;                                                                 // DMA wants to stop the processor from here
    uint32_t nmiAt,irqAt;                                                           // When these lines went low. It is far if they haven't
    uint32_t eventAt;                                                               // The machine has something to do
    uint8_t a,x,y,s,p;                                                              // Registers
    uint8_t bus;                                                                    // What was last on the data bus
    uint16_t pc;
    bool isMasked;                                                                  // I, kept up to date while it runs
    bool isJammed;                                                                  // An opcode that stops it until a reset
    bool isStopping;                                                                // A03Stop() was called
    uint8_t slip;                                                                   // The last was a branch that looks at interrupts early
    uint8_t delayed;                                                                // CLI, SEI, PLP : interrupts use the I of before. 2, or 3 if it was set
    uint8_t single;                                                                 // The debugger : one instruction (2), then stop (1)
    bool hasBreaks;                                                                 // There are breakpoints to look for
    int32_t breakAddress[2];
    bool breakHit;                                                                  // It stopped at one
} A03STATE;

extern A03STATE a03;

#define A03_P_N             (0x80)                                                  // Status register bits.
#define A03_P_V             (0x40)
#define A03_P_U             (0x20)                                                  // (Always 1)
#define A03_P_B             (0x10)
#define A03_P_D             (0x08)
#define A03_P_I             (0x04)
#define A03_P_Z             (0x02)
#define A03_P_C             (0x01)

void A03Execute(void);                                                              // In a03_execute.h : run until A03Stop()
void A03Reset(bool isPower);                                                        // The same : as the reset button, or power
void A03Stop(void);                                                                 // After this instruction
void A03Refresh(void);                                                              // One of the times above was changed

int A03Disassemble(uint16_t address,uint8_t (*read)(uint16_t),char *buffer);        // Its length ; 20 characters
