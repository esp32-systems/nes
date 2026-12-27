// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_mapper.h
//      Purpose :   What a cartridge's mapper can do, and what the machine asks of it
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A mapper is a row in one of the tables : its number and its functions. It changes banks with the MAPxxx functions, which take
//      any number : it goes round if there aren't as many, and a negative one is from the end. The time is a03.cycle.
//

#pragma once

#include "common_module.h"
#include "nes_module.h"

typedef struct {
    int number;                                                                     // As in the file. More than 255 if it is NES 2.0
    const char *name;
    void (*reset)(void);                                                            // The banks as they are when it is turned on
    void (*write)(uint16_t address,uint8_t data);                                   // $8000 to $FFFF
    void (*writeLow)(uint16_t address,uint8_t data);                                // $4020 to $7FFF, if it isn't plain memory
    int (*readLow)(uint16_t address);                                               // The same. -1 : nothing there
    void (*event)(void);                                                            // mapEventAt has come
    int (*wait)(void);                                                              // How many more times line 12 must rise for an interrupt. 0 : none will
} MAPPER;

extern const MAPPER *mapper;                                                        // The one that is in
extern const MAPPER mappersNintendo[],mappersFamicom[],mappersSimple[],mappersOther[],mappersMMC5[],mappersCopies[]; // Each ends with a NULL name

//
//      What the machine has for them (nes_machine.c)
//
extern const uint8_t *mchRead[32];                                                  // For each 2K : add the address. NULL if it isn't plain
extern uint8_t *mchWrite[32];
static inline uint8_t *MCHBias(const uint8_t *p,int address) { return (uint8_t *)((uintptr_t)p - address); } // To have an address added
extern uint8_t mchNames[0x1000];                                                    // The 2K for name tables. (4K, for the cartridges with their own)
extern uint32_t mapEventAt;                                                         // Set these, then MCHPlan()
void MCHPlan(void);
void MCHMapperIRQ(uint32_t at,bool isOn);                                           // The mapper's interrupt line goes low then, or it is let go
uint32_t MCHCycleOf(uint32_t time);                                                 // The master clock's time, as a cycle
uint32_t MCHNow(void);                                                              // The master clock's, now

//
//      nes_mapper.c
//
void MAPReset(void);
void MAPPrg8(int slot,int bank);                                                    // Slot 0 is $8000, to 3
void MAPPrg16(int slot,int bank);
void MAPPrg32(int bank);
void MAPLowPrg(int bank);                                                           // ROM at $6000
void MAPLowRAM(int bank,bool isWritten);                                            // Its RAM there
void MAPLowNone(void);
void MAPChr1(int slot,int bank);
void MAPChr2(int slot,int bank);
void MAPChr4(int slot,int bank);
void MAPChr8(int bank);
void MAPChrRAM1(int slot,int bank);                                                 // RAM, in one that has both
void MAPChrNames(int slot,int page);                                                // The name tables' memory, as patterns
void MAPSprites1(int slot,int bank);                                                // MMC5 : after this the sprites have their own
enum { MIRROR_VERTICAL,MIRROR_HORIZONTAL,MIRROR_LOW,MIRROR_HIGH,MIRROR_FOUR };
void MAPMirror(int how);
void MAPNames(int slot,int page);                                                   // Which 1K of the name tables' memory
void MAPNamesAt(int slot,const uint8_t *from,uint8_t *to);                          // Something else
int MAPPrgBanks(void);                                                              // How many 8K it has
int MAPChrBanks(void);                                                              // and 1K

//
//      A counter of line 12's rises, as MMC3 has, for those that are like it (nes_nintendo.c)
//
extern struct MMC3 {
    uint8_t select,banks[8],latch,counter;
    bool isReloading,isEnabled,isOld;                                               // isOld : no interrupt if the latch is 0
    int delay;                                                                      // Cycles more
    int prgAnd,prgOr,chrAnd,chrOr;                                                  // Those in several games in one
    void (*map)(void);                                                              // Other than _Map()
} mmc3;
void MMC3Reset(void);
void MMC3Write(uint16_t address,uint8_t data);
void MMC3Map(void);
int MMC3Prg(int slot);                                                              // Which bank it wants
int MMC3Chr(int slot);
int MMC3Wait(void);
void MMC3Watch(void);                                                               // Line 12, as it does
//
//      A counter of cycles : "left" of them to go when it was at "from". (nes_mapper.c)
//
typedef struct { uint32_t from;int32_t left;bool isOn; } CYCLES;
int32_t CYCGet(const CYCLES *c);                                                    // Now
void CYCSet(CYCLES *c,int32_t left,bool isOn);                                      // mapEventAt is when it gets to 0, if it is on

//      nes_arcade.c
bool ARCIs(const CARTRIDGE *c);
bool ARCIsDouble(uint32_t check);                                                   // Needs two processors, that talk
void ARCReset(void);
void ARCUpdate(const uint8_t *pads);                                                // Each frame
uint8_t ARCRead(int port,uint8_t data);                                             // All of $4016 or $4017, but bit 7
void ARCWrite(uint8_t data);                                                        // $4016
void ARCReset99(void);
int ARCRead206(uint16_t address);
void ARCMakePalette(uint8_t (*to)[3]);
