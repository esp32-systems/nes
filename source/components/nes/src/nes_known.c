// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_known.c
//      Purpose :   Cartridges whose files are often wrong about them
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The header of an old file was typed in by someone, and many are wrong : another mapper, four name tables that aren't there, no
//      battery. These were found by comparing files with the same ROMs and different headers. Each is known by the CRC-32 of its ROMs.
//      A header in the newer form (NES 2.0) is believed.
//

#include <stdlib.h>
#include "nes_mapper.h"

#define SIDE            (1)                                                         // As in the header's byte 6
#define BATTERY         (2)

static const struct { uint32_t check;uint8_t mapper,submapper,flags; } known[] = {
    { 0x9BDE3267,3,0,SIDE },                        // Adventures of Dino Riki, The
    { 0x55773880,2,0,SIDE },                        // Adventures of Gilligan's Island, The
    { 0x5BC9D7A1,1,0,BATTERY },                     // Al Unser Jr. Turbo Racing
    { 0xCBF4366F,118,0,SIDE },                      // Alien Syndrome
    { 0xF304F1B9,2,0,SIDE },                        // Archon
    { 0x1771EA8F,3,0,SIDE },                        // Athletic World
    { 0x6CD46979,3,0,SIDE },                        // Bandai Golf - Challenge Pebble Beach
    { 0x15FE6D0F,5,0,BATTERY },                     // Bandit Kings of Ancient China
    { 0xF00584B6,4,0,BATTERY },                     // Base Wars
    { 0x1F6EA423,1,0,BATTERY },                     // Baseball Simulator 1.000
    { 0x18A9F0D9,4,0,BATTERY },                     // Baseball Stars II
    { 0xB5E38091,4,0,SIDE },                        // ContraForce
    { 0xC2730C30,34,0,0 },                          // Deadly Towers
    { 0x8EAB381C,79,0,SIDE },                       // Deathbots
    { 0x43D01C10,4,0,BATTERY },                     // Deja Vu
    { 0xEB9960EE,3,0,SIDE },                        // Destination Earthstar
    { 0x811F06D9,66,0,SIDE },                       // Dragon Power
    { 0xA86A5318,1,0,BATTERY },                     // Dragon Warrior III
    { 0xBD29178A,79,0,0 },                          // Dudes With Attitude
    { 0x1B71CCDB,4,0,0 },                           // Gauntlet II
    { 0x0EC6C023,5,0,BATTERY },                     // Gemfire
    { 0x2225C20F,1,0,BATTERY },                     // Genghis Khan
    { 0x2BC25D5A,1,0,0 },                           // Ghoul School
    { 0x90C773C1,118,0,SIDE },                      // Goal! Two
    { 0xBE250388,4,0,BATTERY },                     // Gold Medal Challenge '92
    { 0xBEB8AB01,66,0,SIDE },                       // Gumshoe
    { 0x1D41CC8C,3,0,SIDE },                        // Gyruss
    { 0x92A3D007,34,0,SIDE },                       // Impossible Mission II
    { 0x4B041B6B,7,0,0 },                           // Ivan Ironman Stewart's Super Off-Road
    { 0x7156CB4D,1,0,0 },                           // Jim Henson's Muppet Adventure - Chaos at the Carnival
    { 0xCF322BB3,3,0,SIDE },                        // John Elway's Quarterback
    { 0x7474AC92,4,0,0 },                           // Kabuki - Quantum Fighter
    { 0x00837960,4,0,BATTERY },                     // King's Quest V
    { 0x91E2E863,4,0,BATTERY },                     // Magician
    { 0x0D9F5BD1,1,0,BATTERY },                     // Maniac Mansion
    { 0xF05870D5,79,0,SIDE },                       // Mermaids of Atlantis - The Riddle of the Magic Bubble
    { 0xE62E3382,71,0,SIDE },                       // MiG 29 - Soviet Fighter
    { 0x33716316,3,1,SIDE },                        // Mickey Mouse : its writes don't allow for the ROM being on the bus
    { 0xAE52DECE,0,0,SIDE },                        // Millipede
    { 0x5DA9CEC8,11,0,0 },                          // Mission Cobra
    { 0x44C3D8F8,90,0,SIDE },                       // Mortal Kombat 3, Special 56 Peoples
    { 0xB5D28EA2,3,0,SIDE },                        // Mystery Quest
    { 0xB9B4D9E0,118,0,0 },                         // NES Play Action Football
    { 0x02CC3973,3,0,SIDE },                        // Ninja Kid
    { 0x4642DDA6,1,0,BATTERY },                     // Nobunaga's Ambition
    { 0x8CE478DB,5,0,BATTERY },                     // Nobunaga's Ambition 2
    { 0x2538D860,1,0,0 },                           // Pinball Quest
    { 0x6E0EB43E,2,0,SIDE },                        // Puss 'n Boots - Pero's Great Adventure
    { 0xEB61133B,3,0,0 },                           // Puzznic
    { 0xC0B23520,3,0,SIDE },                        // Q-bert
    { 0x62EF6C79,232,0,SIDE },                      // Quattro Sports
    { 0xB19A55DD,64,0,0 },                          // Road Runner
    { 0x810B7AB9,2,0,SIDE },                        // Robo Warrior
    { 0xF92BE3EC,64,0,0 },                          // Rolling Thunder
    { 0xF011E490,5,0,BATTERY },                     // Romance of The Three Kingdoms II
    { 0xBE3BF3B3,1,0,BATTERY },                     // Shingen The Ruler
    { 0xCA0A869E,11,0,SIDE },                       // Silent Assault
    { 0xC7197FB1,3,0,0 },                           // Spy Hunter
    { 0xFCE408A4,3,0,SIDE },                        // Star Force
    { 0x889129CB,4,0,BATTERY },                     // Startropics
    { 0xD054FFB0,4,0,BATTERY },                     // Startropics II - Zoda's Revenge
    { 0x419461D0,2,0,SIDE },                        // Super Cars
    { 0xD26EFD78,66,0,SIDE },                       // Super Mario Bros. + Duck Hunt
    { 0xD74B2719,3,0,SIDE },                        // Super Team Games
    { 0x179A0D57,4,0,BATTERY },                     // Tecmo Super Bowl
    { 0xD4D9E21A,0,0,0 },                           // Tennis
    { 0xC3C7A568,3,0,0 },                           // Tiger-Heli
    { 0xFC3E5C86,2,0,SIDE },                        // Trojan
    { 0x4823EEFE,1,0,BATTERY },                     // Ultima - Warriors of Destiny
    { 0x892434DD,71,0,SIDE },                       // Ultimate Stuntman
    { 0x2D41EF92,2,0,SIDE },                        // Uncanny X-Men, The
    { 0x07EB2C12,189,1,SIDE },                      // Street Fighter IV : its banks are chosen by other bits
    { 0x60BFEB0C,90,0,0 },                          // Mortal Kombat 2
    { 0x52C501D0,206,0,SIDE },                      // VS. TKO Boxing
    { 0xFFBEF374,2,0,SIDE },                        // VS. Castlevania
    { 0xD9D2F56B,0,0,SIDE },                        // Lunar Pool
    { 0x57C12280,1,0,0 },                           // Demon Sword
    { 0xC9EE15A7,3,0,SIDE },                        // Aladdin 3
    { 0xDA6CCD81,3,1,SIDE },                        // Argus : it checks that the ROM isn't on the bus
    { 0x3917C923,3,1,SIDE },                        // Space Boy, for a copier
    { 0x3A3CD775,0,0,0 },                           // Exerion
    { 0x26C8B0BB,0,0,SIDE },                        // Nuts & Milk
    { 0x2E326A1D,4,0,SIDE },                        // R.B.I. Baseball
    { 0x34338616,4,0,SIDE },                        // R.B.I. Baseball 3
    { 0xA1270E6A,2,0,SIDE },                        // Uncanny X-Men, The
    { 0xAA8AB039,2,0,SIDE },                        // Wayne Gretzky Hockey
    { 0xEDCF1B71,7,0,0 },                           // Solstice
    { 0xF20AE892,0,0,SIDE },                        // Track & Field
    { 0x96CE586E,189,0,0 },                         // Street Fighter II - The World Warrior, which says 187
    { 0x19C1ED51,150,1,SIDE },                      // Poker III, which says 243. Its patterns' banks are in another order in the file
    { 0,0,0,0 }
};

/**
 * @brief      Put right what is known to be wrong.
 *
 * @param      c      The cartridge, from its header
 * @param[in]  check  The CRC-32 of its ROMs
 *
 * @return     true if it has a battery, whatever the header says.
 */
bool CARCorrect(CARTRIDGE *c,uint32_t check) {
    for (int i = 0;known[i].check != 0;i++) if (known[i].check == check) {
        c->mapper = known[i].mapper;c->submapper = known[i].submapper;
        c->isVertical = (known[i].flags & SIDE) != 0;c->hasFourScreens = false;
        return (known[i].flags & BATTERY) != 0;
    }
    if (c->mapper == 0 && c->prgSize > 0x8000) c->mapper = 4;                       // Too big to have no mapper : these are the most likely.
    else if (c->mapper == 0 && c->chrSize > 0x2000) c->mapper = 3;
    return false;
}
