// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_famicom.c
//      Purpose :   Konami's, Namco's, Sunsoft's, Irem's, Taito's, Bandai's, Jaleco's and Tengen's mappers
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Many of them have a counter of the processor's cycles. It isn't counted : when it is set, the time that it will finish is worked
//      out (CYCSet()), and what it has in it is only worked out if it is read.
//

#include <string.h>
#include "nes_mapper.h"
#include "nes_extra.h"

static uint8_t prg[4],control,latch,command;
static uint16_t chr[8];
static CYCLES counter;

static void _Clear(void) { memset(prg,0,sizeof(prg));memset(chr,0,sizeof(chr));control = latch = command = 0;CYCSet(&counter,0,false); }
static void _FourWays(int n) { MAPMirror((n & 3) == 0 ? MIRROR_VERTICAL : (n & 3) == 1 ? MIRROR_HORIZONTAL : (n & 3) == 2 ? MIRROR_LOW : MIRROR_HIGH); }

// *******************************************************************************************
//
//                                     Konami's counter
//
// *******************************************************************************************

//
//      It counts up, and starts again from what it was given. A count is 341 thirds of a cycle (a line), or 3 (a cycle), so what is kept is
//      how many thirds there are before it is full.
//
static struct { uint8_t latch,control;int32_t thirds; } vrc;

static int32_t _VRCWhole(void) { return (0x100 - vrc.latch) * ((vrc.control & 4) ? 3 : 341); }
static void _VRCGo(void) { CYCSet(&counter,(vrc.thirds + 2) / 3,(vrc.control & 2) != 0); }
static void _VRCStop(void) { if (counter.isOn) vrc.thirds -= (int32_t)(a03.cycle - counter.from) * 3; }

static void _VRCControl(uint8_t data) {
    _VRCStop();
    vrc.control = data;
    if (data & 2) vrc.thirds = _VRCWhole();
    MCHMapperIRQ(0,false);
    _VRCGo();
}
static void _VRCAcknowledge(void) {
    _VRCStop();
    vrc.control = (vrc.control & 5) | ((vrc.control & 1) << 1);
    MCHMapperIRQ(0,false);
    _VRCGo();
}
static void _VRCFull(void) {
    MCHMapperIRQ(mapEventAt,true);
    vrc.thirds += _VRCWhole();                                                      // (Those left over count for the next.)
    _VRCStop();_VRCGo();
}

// *******************************************************************************************
//
//                                      VRC1, VRC2, VRC4
//
// *******************************************************************************************

static void _MapVRC4(void) {
    MAPPrg8((control & 2) ? 2 : 0,prg[0]);MAPPrg8((control & 2) ? 0 : 2,-2);MAPPrg8(1,prg[1]);MAPPrg8(3,-1);
}

/**
 * @brief      Each board has two other address lines as its low two. If the file doesn't say which, either will do.
 */
static int _LinesVRC4(uint16_t a) {
    const int s = cartridge.submapper;
    #define LINE(n) ((a >> (n)) & 1)
    int low = 0,high = 0;
    switch (cartridge.mapper) {
        case 21: if (s != 2) { low |= LINE(1);high |= LINE(2); } if (s != 1) { low |= LINE(6);high |= LINE(7); } break;
        case 22: low = LINE(1);high = LINE(0);break;
        case 25: if (s != 2) { low |= LINE(1);high |= LINE(0); } if (s != 1 && s != 3) { low |= LINE(3);high |= LINE(2); } break;
        default: if (s != 2) { low |= LINE(0);high |= LINE(1); } if (s == 0 || s == 2) { low |= LINE(2);high |= LINE(3); } break;
    }
    return low | (high << 1);
}

static void _WriteVRC4(uint16_t address,uint8_t data) {
    const int n = _LinesVRC4(address);
    const bool isTwo = cartridge.mapper == 22 || cartridge.submapper == 3;
    switch (address >> 12) {
        case 0x8: prg[0] = data & 0x1F;_MapVRC4();break;
        case 0xA: prg[1] = data & 0x1F;_MapVRC4();break;
        case 0x9:
            if (n < 2 || isTwo) _FourWays((isTwo || data > 3) ? data & 1 : data);   // (Wai Wai World writes $FF.)
            else if (n == 2) { control = data;_MapVRC4(); }
            break;
        case 0xF:
            if (isTwo) break;
            if (n == 0) vrc.latch = (vrc.latch & 0xF0) | (data & 15);
            if (n == 1) vrc.latch = (vrc.latch & 0x0F) | (data << 4);
            if (n == 2) _VRCControl(data);
            if (n == 3) _VRCAcknowledge();
            break;
        default: {
            const int i = ((address >> 12) - 0xB) * 2 + (n >> 1);
            chr[i] = (n & 1) ? (chr[i] & 0x0F) | ((data & 0x1F) << 4) : (chr[i] & 0x1F0) | (data & 15);
            MAPChr1(i,(cartridge.mapper == 22) ? chr[i] >> 1 : chr[i]);
        }
    }
}
static void _ResetVRC4(void) { _Clear();memset(&vrc,0,sizeof(vrc));_MapVRC4(); }

//      183 : a copy of it, and the address of what is written at $6000 is a bank of ROM there (Shui Guan Pipe, from Gimmick!)
static void _WriteLow183(uint16_t address,uint8_t data) { if (address >= 0x6000) MAPLowPrg(address & 15); }
static void _Reset183(void) { cartridge.submapper = 2;_ResetVRC4();MAPLowPrg(0); }

static void _WriteVRC1(uint16_t address,uint8_t data) {
    switch (address >> 12) {
        case 0x8: MAPPrg8(0,data & 15);break;
        case 0xA: MAPPrg8(1,data & 15);break;
        case 0xC: MAPPrg8(2,data & 15);break;
        case 0x9:
            if (cartridge.mapper == 75) MAPMirror((data & 1) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);
            chr[0] = (chr[0] & 15) | ((data & 2) << 3);chr[1] = (chr[1] & 15) | ((data & 4) << 2);
            MAPChr4(0,chr[0]);MAPChr4(1,chr[1]);
            break;
        case 0xE: chr[0] = (chr[0] & 16) | (data & 15);MAPChr4(0,chr[0]);break;
        case 0xF: chr[1] = (chr[1] & 16) | (data & 15);MAPChr4(1,chr[1]);break;
    }
}

//
//      VRC3 : 16 bits, or the low 8 of them
//
static uint16_t reload;
static void _WriteVRC3(uint16_t address,uint8_t data) {
    const int n = (address >> 12) & 3;
    switch (address >> 12) {
        case 0x8: case 0x9: case 0xA: case 0xB: reload = (reload & ~(15 << (n * 4))) | ((data & 15) << (n * 4));break;
        case 0xC: control = data;MCHMapperIRQ(0,false);CYCSet(&counter,(data & 4) ? 0x100 - (reload & 0xFF) : 0x10000 - reload,(data & 2) != 0);break;
        case 0xD: MCHMapperIRQ(0,false);control = (control & 5) | ((control & 1) << 1);CYCSet(&counter,CYCGet(&counter),(control & 2) != 0);break;
        case 0xF: MAPPrg16(0,data & 7);break;
    }
}
static void _EventVRC3(void) { MCHMapperIRQ(mapEventAt,true);CYCSet(&counter,(control & 4) ? 0x100 - (reload & 0xFF) : 0x10000 - reload,true); }

// *******************************************************************************************
//
//                                         VRC6 and VRC7
//
// *******************************************************************************************

static void _WriteVRC6(uint16_t address,uint8_t data) {
    int n = address & 3;
    if (cartridge.mapper == 26) n = (n >> 1) | ((n & 1) << 1);
    switch (address >> 12) {
        case 0x8: MAPPrg16(0,data & 15);break;
        case 0xC: MAPPrg8(2,data & 31);break;
        case 0x9: case 0xA: case 0xB:
            if (n == 3 && (address >> 12) == 0xB) _FourWays(data >> 2);
            else if (n != 3 || (address >> 12) == 0x9) AUDWrite(AUD_VRC6 | (((address >> 12) - 9) << 2) | n,data,a03.cycle);
            break;
        case 0xD: MAPChr1(n,data);break;
        case 0xE: MAPChr1(4 + n,data);break;
        case 0xF: if (n == 0) vrc.latch = data; else if (n == 1) _VRCControl(data); else if (n == 2) _VRCAcknowledge();break;
    }
}
static void _ResetVRC6(void) { _Clear();memset(&vrc,0,sizeof(vrc));AUDWrite(AUD_CHIP,EXT_VRC6,a03.cycle); }

static void _WriteVRC7(uint16_t address,uint8_t data) {
    const bool n = (address & 0x18) != 0;
    switch (address >> 12) {
        case 0x8: MAPPrg8(n ? 1 : 0,data & 63);break;
        case 0x9:
            if (!n) MAPPrg8(2,data & 63);
            else if (address & 0x20) AUDWrite(AUD_VRC7 | command,data,a03.cycle);
            else command = data & 0x3F;
            break;
        case 0xE:
            if (n) vrc.latch = data;
            else { _FourWays(data);MAPLowRAM(0,true); }
            break;
        case 0xF: if (n) _VRCAcknowledge(); else _VRCControl(data);break;
        default: { const int i = ((address >> 12) - 0xA) * 2 + n;MAPChr1(i,data);break; }
    }
}
static void _ResetVRC7(void) { _Clear();memset(&vrc,0,sizeof(vrc));AUDWrite(AUD_CHIP,EXT_VRC7,a03.cycle); }

// *******************************************************************************************
//
//                                      Namco 163, 175 and 340
//
// *******************************************************************************************

static uint8_t namcoRAM[128],namcoAt,namcoNames[4];

static void _MapNamco(void) {
    for (int i = 0;i < 8;i++) {
        if (chr[i] >= 0xE0 && !(control & ((i < 4) ? 0x40 : 0x80))) MAPChrNames(i,chr[i]); else MAPChr1(i,chr[i]);
    }
    for (int i = 0;i < 4;i++) {
        if (namcoNames[i] >= 0xE0) MAPNames(i,namcoNames[i] & 1);
        else MAPNamesAt(i,cartridge.chr + (namcoNames[i] % MAPChrBanks()) * 0x400,NULL);
    }
}
static void _WriteNamco(uint16_t address,uint8_t data) {
    const int n = (address >> 11) & 15;
    if (n < 8) { chr[n] = data;_MapNamco(); }
    else if (n < 12) { namcoNames[n - 8] = data;_MapNamco(); }
    else if (n == 12) { MAPPrg8(0,data & 63);AUDWrite(AUD_NAMCO | 0x80,data >> 6,a03.cycle); }
    else if (n == 13) { MAPPrg8(1,data & 63);control = data & 0xC0;_MapNamco(); }
    else if (n == 14) MAPPrg8(2,data & 63);
    else namcoAt = data;
}
static void _StepNamco(void) { if (namcoAt & 0x80) namcoAt = 0x80 | ((namcoAt + 1) & 0x7F); }
static void _WriteLowNamco(uint16_t address,uint8_t data) {
    switch (address >> 11) {
        case 0x9: namcoRAM[namcoAt & 0x7F] = data;AUDWrite(AUD_NAMCO | (namcoAt & 0x7F),data,a03.cycle);_StepNamco();break;
        case 0xA: case 0xB: {
            int now = 0x7FFF - CYCGet(&counter);                                    // It counts up to $7FFF, and stays there.
            if (now > 0x7FFF) now = 0x7FFF;
            now = (address & 0x800) ? (now & 0xFF) | ((data & 0x7F) << 8) : (now & 0x7F00) | data;
            if (address & 0x800) command = data & 0x80;
            MCHMapperIRQ(0,false);
            CYCSet(&counter,0x7FFF - now,command != 0);
            break;
        }
    }
}
static int _ReadLowNamco(uint16_t address) {
    switch (address >> 11) {
        case 0x9: { const int data = namcoRAM[namcoAt & 0x7F];_StepNamco();return data; }
        case 0xA: return (0x7FFF - CYCGet(&counter)) & 0xFF;
        case 0xB: return (((0x7FFF - CYCGet(&counter)) >> 8) & 0x7F) | command;
    }
    return -1;
}
static void _Finished(void) { MCHMapperIRQ(mapEventAt,true);CYCSet(&counter,0,false); } // For all that stop when they have finished
static void _ResetNamco(void) {
    _Clear();memset(namcoRAM,0,sizeof(namcoRAM));namcoAt = 0;
    for (int i = 0;i < 8;i++) chr[i] = i;
    for (int i = 0;i < 4;i++) namcoNames[i] = 0xE0 | (cartridge.isVertical ? i & 1 : i >> 1);
    AUDWrite(AUD_CHIP,EXT_NAMCO,a03.cycle);_MapNamco();
}

static void _Write210(uint16_t address,uint8_t data) {
    const int n = (address >> 11) & 15;
    if (n < 8) MAPChr1(n,data);
    else if (n == 12) { MAPPrg8(0,data & 63);if (cartridge.submapper != 1) { static const uint8_t m[4] = { MIRROR_LOW,MIRROR_VERTICAL,MIRROR_HIGH,MIRROR_HORIZONTAL };MAPMirror(m[data >> 6]); } }
    else if (n == 13) MAPPrg8(1,data & 63);
    else if (n == 14) MAPPrg8(2,data & 63);
}

// *******************************************************************************************
//
//                                            Sunsoft's
//
// *******************************************************************************************

static uint8_t soundRegister;
static void _WriteFME7(uint16_t address,uint8_t data) {
    switch (address >> 13) {
        case 4: command = data & 15;break;
        case 5:
            if (command < 8) MAPChr1(command,data);
            else if (command == 8) { if (!(data & 0x40)) MAPLowPrg(data & 63); else if (data & 0x80) MAPLowRAM(data & 63,true); else MAPLowNone(); }
            else if (command < 12) MAPPrg8(command - 9,data & 63);
            else if (command == 12) _FourWays(data);
            else {                                                                  // Its counter goes down, and past 0
                int32_t left = (CYCGet(&counter) - 1) & 0xFFFF;
                if (command == 13) { control = data;MCHMapperIRQ(0,false); }
                if (command == 14) left = (left & 0xFF00) | data;
                if (command == 15) left = (left & 0x00FF) | (data << 8);
                CYCSet(&counter,left + 1,(control & 0x80) != 0);
            }
            break;
        case 6: soundRegister = data;break;
        case 7: if (soundRegister < 16) AUDWrite(AUD_SUNSOFT | soundRegister,data,a03.cycle);break;
    }
}
static void _EventFME7(void) { if (control & 1) MCHMapperIRQ(mapEventAt,true);CYCSet(&counter,0x10000,true); }
static void _ResetFME7(void) { _Clear();soundRegister = 16;AUDWrite(AUD_CHIP,EXT_SUNSOFT,a03.cycle); }

static bool isSecond;                                                               // Of two writes
static void _Write67(uint16_t address,uint8_t data) {
    if (!(address & 0x800)) { MCHMapperIRQ(0,false);return; }
    switch (address >> 12) {
        case 0x8: case 0x9: case 0xA: case 0xB: MAPChr2((address >> 12) & 3,data);break;
        case 0xC: {
            const int32_t left = (CYCGet(&counter) - 1) & 0xFFFF;
            CYCSet(&counter,(isSecond ? (left & 0xFF00) | data : (left & 0xFF) | (data << 8)) + 1,counter.isOn);
            isSecond = !isSecond;
            break;
        }
        case 0xD: isSecond = false;CYCSet(&counter,CYCGet(&counter),(data & 0x10) != 0);break;
        case 0xE: _FourWays(data);break;
        case 0xF: MAPPrg16(0,data & 15);break;
    }
}
static void _Event67(void) { MCHMapperIRQ(mapEventAt,true);CYCSet(&counter,0x10000,false); }

static uint8_t names68[2];
static void _Map68(void) {
    static const uint8_t which[4][4] = { { 0,1,0,1 },{ 0,0,1,1 },{ 0,0,0,0 },{ 1,1,1,1 } };
    if (!(control & 0x10)) { _FourWays(control);return; }
    for (int i = 0;i < 4;i++) MAPNamesAt(i,cartridge.chr + ((names68[which[control & 3][i]] | 0x80) % MAPChrBanks()) * 0x400,NULL);
}
static void _Write68(uint16_t address,uint8_t data) {
    const int n = (address >> 12) & 7;
    if (n < 4) MAPChr2(n,data);
    else if (n < 6) { names68[n - 4] = data;_Map68(); }
    else if (n == 6) { control = data;_Map68(); }
    else MAPPrg16(0,data & 15);
}

static void _Write89(uint16_t address,uint8_t data) { MAPPrg16(0,(data >> 4) & 7);MAPChr8((data & 7) | ((data & 0x80) >> 4));MAPMirror((data & 8) ? MIRROR_HIGH : MIRROR_LOW); }
static void _Write93(uint16_t address,uint8_t data) { MAPPrg16(0,(data >> 4) & 7); }
static void _Write184(uint16_t address,uint8_t data) { if (address >= 0x6000) { MAPChr4(0,data & 7);MAPChr4(1,4 | ((data >> 4) & 7)); } }

// *******************************************************************************************
//
//                                           Irem's
//
// *******************************************************************************************

static void _Write32(uint16_t address,uint8_t data) {
    switch (address >> 12) {
        case 0x8: prg[0] = data & 31;break;
        case 0x9: control = data & 2;if (cartridge.submapper != 1) MAPMirror((data & 1) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);break;
        case 0xA: prg[1] = data & 31;break;
        case 0xB: MAPChr1(address & 7,data);return;
    }
    _MapVRC4();                                                                     // (The same as that)
}

static void _Write65(uint16_t address,uint8_t data) {
    switch (address & 0xF007) {
        case 0x8000: prg[0] = data & 63;_MapVRC4();break;
        case 0xA000: prg[1] = data & 63;_MapVRC4();break;
        case 0x9000: control = (data & 0x80) >> 6;_MapVRC4();break;
        case 0x9001: MAPMirror((data >> 6) == 0 ? MIRROR_VERTICAL : (data >> 6) == 2 ? MIRROR_HORIZONTAL : MIRROR_LOW);break;
        case 0x9003: MCHMapperIRQ(0,false);CYCSet(&counter,CYCGet(&counter),(data & 0x80) != 0 && CYCGet(&counter) > 0);break;
        case 0x9004: MCHMapperIRQ(0,false);CYCSet(&counter,reload,counter.isOn);break;
        case 0x9005: reload = (reload & 0xFF) | (data << 8);break;
        case 0x9006: reload = (reload & 0xFF00) | data;break;
        default: if ((address >> 12) == 0xB) MAPChr1(address & 7,data);
    }
}
static void _Reset65(void) { _Clear();reload = 0;prg[1] = 1;_MapVRC4(); }

static void _Write97(uint16_t address,uint8_t data) { MAPPrg16(1,data & 15);MAPMirror((data & 0x80) ? MIRROR_VERTICAL : MIRROR_HORIZONTAL); }
static void _Reset97(void) { MAPPrg16(0,-1);MAPPrg16(1,0); }
static void _Write78(uint16_t address,uint8_t data) {
    MAPPrg16(0,data & 7);MAPChr8(data >> 4);
    if (cartridge.submapper == 3 || cartridge.hasFourScreens) { cartridge.hasFourScreens = false;MAPMirror((data & 8) ? MIRROR_VERTICAL : MIRROR_HORIZONTAL); } // Holy Diver
    else MAPMirror((data & 8) ? MIRROR_HIGH : MIRROR_LOW);
}
static void _Write77(uint16_t address,uint8_t data) { MAPPrg32(data & 15);MAPChr2(0,data >> 4); }
static void _Reset77(void) {
    MAPPrg32(0);MAPChr2(0,0);
    for (int i = 2;i < 8;i++) MAPChrRAM1(i,i);
    for (int i = 0;i < 4;i++) MAPNames(i,i);
}

// *******************************************************************************************
//
//                                           Taito's
//
// *******************************************************************************************

static void _Write33(uint16_t address,uint8_t data) {
    const int n = address & 0xE003;
    if (cartridge.mapper == 48 && n >= 0xC000) {                                    // MMC3's counter, a little later
        if (n == 0xC000) MMC3Write(0xC000,data ^ 0xFF);
        else if (n == 0xC001) MMC3Write(0xC001,0);
        else if (n == 0xC002) MMC3Write(0xE001,0);
        else if (n == 0xC003) MMC3Write(0xE000,0);
        else if (n == 0xE000) MAPMirror((data & 0x40) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);
        return;
    }
    switch (n) {
        case 0x8000: MAPPrg8(0,data & 63);if (cartridge.mapper == 33) MAPMirror((data & 0x40) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);break;
        case 0x8001: MAPPrg8(1,data & 63);break;
        case 0x8002: MAPChr2(0,data);break;
        case 0x8003: MAPChr2(1,data);break;
        case 0xA000: case 0xA001: case 0xA002: case 0xA003: MAPChr1(4 + (n & 3),data);break;
    }
}
static void _Reset48(void) { MMC3Reset();mmc3.delay = 4;MAPPrg8(2,-2);MAPPrg8(3,-1); }

//
//      X1-005 (80, 207) has 128 bytes of RAM, and X1-017 (82) 5K. Their registers are at the end of it.
//
static void _Write80(uint16_t address,uint8_t data) {
    const bool is82 = cartridge.mapper == 82;
    if (address < 0x6000) return;
    const int at = is82 ? address & 0x1FFF : 0x1F00 | (address & 0x7F);
    if (is82 ? address < 0x7400 : address >= 0x7F00) { if (cartridge.wramSize > 0) cartridge.wram[at] = data;return; }
    const int n = address & (is82 ? 0xFFFF : 0xFF7F);
    if ((is82 ? 0x7EF0 : 0x7E70) != (n & 0xFFF0)) return;
    const int r = n & 15,flip = (is82 && (control & 2)) ? 4 : 0;
    if (r < 2) {
        chr[r] = data;
        for (int i = 0;i < 2;i++) MAPChr1((r * 2 + i) ^ flip,(data & (cartridge.mapper == 207 ? 0x7E : 0xFE)) | i);
        if (cartridge.mapper == 207) for (int i = 0;i < 2;i++) MAPNames(r * 2 + i,data >> 7);
    } else if (r < 6) { chr[r] = data;MAPChr1((r + 2) ^ flip,data); }
    else if (r == 6 && cartridge.mapper != 207) {
        MAPMirror((data & 1) ? MIRROR_VERTICAL : MIRROR_HORIZONTAL);
        if (is82 && ((control ^ data) & 2)) { control = data;for (int i = 0;i < 6;i++) _Write80(0x7EF0 + i,chr[i]); }
    } else if (is82 && r >= 10 && r < 13) MAPPrg8(r - 10,data >> 2);
    else if (!is82 && r >= 10) MAPPrg8((r - 10) >> 1,data);
}
static int _Read80(uint16_t address) {
    if (address < 0x6000 || cartridge.wramSize == 0) return -1;
    if (cartridge.mapper == 82) return (address < 0x7400) ? cartridge.wram[address & 0x1FFF] : 0;
    return (address >= 0x7F00) ? cartridge.wram[0x1F00 | (address & 0x7F)] : -1;
}
static void _Reset80(void) { _Clear();MAPLowNone(); }

// *******************************************************************************************
//
//                                            Bandai's
//
// *******************************************************************************************

//
//      16 (and 159) may have an EEPROM on a serial bus (I2C) : its clock and data are bits 5 and 6 of a register. It is kept at the
//      start of "wram".
//
static struct { uint8_t clock,data,shifter,count,address,output;enum { IDLE,DEVICE,ADDRESS,WRITING,READING } state;bool isAcknowledging,isOut; } eeprom;

static void _Wires(uint8_t clock,uint8_t data) {
    const uint8_t mask = (cartridge.mapper == 159) ? 0x7F : 0xFF;
    if (clock && eeprom.clock && data != eeprom.data) {                             // The data changes while the clock is high : start, or stop
        eeprom.state = data ? IDLE : DEVICE;eeprom.count = 0;eeprom.isAcknowledging = false;eeprom.output = 1;
    } else if (clock && !eeprom.clock) {                                            // It goes up : a bit
        if (eeprom.state != IDLE && !eeprom.isAcknowledging && eeprom.state != READING && eeprom.count < 8) {
            eeprom.shifter = (eeprom.shifter << 1) | data;eeprom.count++;
        } else if (eeprom.state == READING && eeprom.isAcknowledging && data) eeprom.state = IDLE;
    } else if (!clock && eeprom.clock) {                                            // Down : what it says for the next
        if (eeprom.isAcknowledging) {
            eeprom.isAcknowledging = false;eeprom.count = 0;eeprom.output = 1;
            if (eeprom.isOut) { eeprom.isOut = false;eeprom.state = READING; }
            if (eeprom.state == READING) eeprom.shifter = cartridge.wram[eeprom.address & mask];
        } else if (eeprom.count == 8 && eeprom.state != IDLE) {
            eeprom.isAcknowledging = true;eeprom.output = (eeprom.state == READING) ? 1 : 0;
            switch (eeprom.state) {
                case DEVICE:
                    if (cartridge.mapper == 159) { eeprom.address = eeprom.shifter >> 1;eeprom.state = WRITING; } else eeprom.state = ADDRESS;
                    if (eeprom.shifter & 1) eeprom.isOut = true;
                    break;
                case ADDRESS: eeprom.address = eeprom.shifter;eeprom.state = WRITING;break;
                case WRITING: cartridge.wram[eeprom.address & mask] = eeprom.shifter;eeprom.address = (eeprom.address & 0xF8) | ((eeprom.address + 1) & 7);break;
                case READING: eeprom.address++;break;
                default: break;
            }
        }
        if (eeprom.state == READING && !eeprom.isAcknowledging && eeprom.count < 8) { eeprom.output = eeprom.shifter >> 7;eeprom.shifter <<= 1;eeprom.count++; }
    }
    eeprom.clock = clock;eeprom.data = data;
}

static void _WriteFCG(uint16_t address,uint8_t data) {
    const int n = address & 15;
    const bool isLatched = address >= 0x8000;                                       // The later chip copies the counter from a latch.
    if (n < 8) { if (cartridge.mapper == 153) { control = data & 1;MAPPrg16(0,prg[0] | (control << 4));MAPPrg16(1,15 | (control << 4)); } else MAPChr1(n,data); }
    else if (n == 8) { prg[0] = data & 15;MAPPrg16(0,prg[0] | (control << 4)); }
    else if (n == 9) _FourWays(data);
    else if (n == 10) {
        MCHMapperIRQ(0,false);
        const int32_t left = isLatched ? reload : CYCGet(&counter);
        CYCSet(&counter,(left > 0) ? left : (data & 1) ? 1 : 0,(data & 1) != 0);
    } else if (n < 13) {
        if (!isLatched) reload = CYCGet(&counter);
        reload = (n == 11) ? (reload & 0xFF00) | data : (reload & 0xFF) | (data << 8);
        if (!isLatched) CYCSet(&counter,reload,counter.isOn);
    } else if (n == 13) { if (cartridge.mapper == 153) MAPLowRAM(0,true); else _Wires((data >> 5) & 1,(data >> 6) & 1); }
}
static void _WriteLowFCG(uint16_t address,uint8_t data) { if (address >= 0x6000 && cartridge.submapper != 5) _WriteFCG(address,data); }
static int _ReadLowFCG(uint16_t address) { return (address >= 0x6000 && cartridge.submapper != 4) ? (a03.bus & 0xEF) | (eeprom.output << 4) : -1; }
static void _ResetFCG(void) {
    _Clear();reload = 0;memset(&eeprom,0,sizeof(eeprom));eeprom.output = 1;
    if (cartridge.mapper == 153) MAPPrg16(1,15); else MAPLowNone();
}

// *******************************************************************************************
//
//                                           Jaleco's
//
// *******************************************************************************************

static int32_t _Mask18(void) { return (control & 8) ? 0xF : (control & 4) ? 0xFF : (control & 2) ? 0xFFF : 0xFFFF; }
static uint16_t above18;                                                            // The part of the counter that isn't counting

static void _Write18(uint16_t address,uint8_t data) {
    const int n = ((address >> 10) & 0x1C) | (address & 3);                         // 4 to each $1000
    data &= 15;
    if (n < 8) {
        if (n >= 6) { if (n == 6) MAPLowRAM(0,(data & 2) != 0);return; }
        const int i = n >> 1;
        prg[i] = (n & 1) ? (prg[i] & 15) | (data << 4) : (prg[i] & 0xF0) | data;
        MAPPrg8(i,prg[i]);
    } else if (n < 24) {
        const int i = (n - 8) >> 1;
        chr[i] = (n & 1) ? (chr[i] & 15) | (data << 4) : (chr[i] & 0xF0) | data;
        MAPChr1(i,chr[i]);
    } else if (n < 28) reload = (reload & ~(15 << ((n & 3) * 4))) | (data << ((n & 3) * 4));
    else if (n == 28) { MCHMapperIRQ(0,false);above18 = reload & ~_Mask18();CYCSet(&counter,(reload & _Mask18()) + 1,(control & 1) != 0); }
    else if (n == 29) {
        MCHMapperIRQ(0,false);
        const int32_t now = above18 | ((CYCGet(&counter) - 1) & _Mask18());
        control = data;above18 = now & ~_Mask18();
        CYCSet(&counter,(now & _Mask18()) + 1,(data & 1) != 0);
    } else if (n == 30) { static const uint8_t m[4] = { MIRROR_HORIZONTAL,MIRROR_VERTICAL,MIRROR_LOW,MIRROR_HIGH };MAPMirror(m[data & 3]); }
}
static void _Event18(void) { MCHMapperIRQ(mapEventAt,true);CYCSet(&counter,_Mask18() + 1,true); }

static void _Write72(uint16_t address,uint8_t data) {                               // The two top bits must go up.
    const uint8_t rising = data & ~control;
    control = data;
    if (rising & 0x80) MAPPrg16((cartridge.mapper == 92) ? 1 : 0,data & 15);
    if (rising & 0x40) MAPChr8(data & 15);
}
static void _Reset92(void) { _Clear();MAPPrg16(0,0);MAPPrg16(1,-1); }
static void _Write87(uint16_t address,uint8_t data) { if (address >= 0x6000) MAPChr8((cartridge.mapper == 101) ? data : ((data & 1) << 1) | ((data >> 1) & 1)); }
static void _Write86(uint16_t address,uint8_t data) { if ((address & 0xF000) == 0x6000) { MAPPrg32((data >> 4) & 3);MAPChr8((data & 3) | ((data >> 4) & 4)); } }
static void _Write140(uint16_t address,uint8_t data) { if (address >= 0x6000) { MAPPrg32((data >> 4) & 3);MAPChr8(data & 15); } }
static void _Reset140(void) { MAPPrg32(0);MAPLowNone(); }

// *******************************************************************************************
//
//                                           Tengen's
//
// *******************************************************************************************

//
//      RAMBO-1 : like MMC3, with more banks, and its counter can count 4 cycles at a time.
//
static struct { uint8_t banks[16];bool isCycles; } rambo;

static void _MapRambo(void) {
    const uint8_t *b = rambo.banks;
    const int s = mmc3.select,flip = (s & 0x80) ? 4 : 0;
    MAPPrg8(0,(s & 0x40) ? b[15] : b[6]);MAPPrg8(1,b[7]);MAPPrg8(2,(s & 0x40) ? b[6] : b[15]);MAPPrg8(3,-1);
    const uint8_t c[8] = { (s & 0x20) ? b[0] : b[0] & 0xFE,(s & 0x20) ? b[8] : b[0] | 1,(s & 0x20) ? b[1] : b[1] & 0xFE,(s & 0x20) ? b[9] : b[1] | 1,b[2],b[3],b[4],b[5] };
    for (int i = 0;i < 8;i++) { MAPChr1(i ^ flip,c[i]);if (cartridge.mapper == 158 && (i ^ flip) < 4) MAPNames(i ^ flip,c[i] >> 7); }
}

static int _CyclesRambo(void) { return ((mmc3.isReloading || mmc3.counter == 0) ? mmc3.latch + 1 : mmc3.counter) * 4; }
static void _GoRambo(void) { CYCSet(&counter,_CyclesRambo() + 1,rambo.isCycles && mmc3.isEnabled); }

static void _WriteRambo(uint16_t address,uint8_t data) {
    switch (address & 0xE001) {
        case 0x8000: mmc3.select = data;_MapRambo();break;
        case 0x8001: rambo.banks[mmc3.select & 15] = data;_MapRambo();break;
        case 0xA000: if (cartridge.mapper == 64) MAPMirror((data & 1) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);break;
        case 0xC001:
            MMC3Write(0xC001,0);
            rambo.isCycles = (data & 1) != 0;
            if (rambo.isCycles) ppu.high = NULL; else if (ppu.high == NULL) MMC3Watch();
            _GoRambo();
            break;
        case 0xC000: case 0xE000: case 0xE001: MMC3Write(address,data);if (rambo.isCycles && (address & 0xE000) == 0xE000) _GoRambo();break;
    }
}
static void _EventRambo(void) { MCHMapperIRQ(mapEventAt,true);mmc3.counter = 0;mmc3.isReloading = false;_GoRambo(); }
static int _WaitRambo(void) { return rambo.isCycles ? 0 : MMC3Wait(); }
static void _ResetRambo(void) {
    _Clear();MMC3Reset();mmc3.delay = 4;memset(&rambo,0,sizeof(rambo));
    for (int i = 0;i < 8;i++) rambo.banks[i] = mmc3.banks[i];
    rambo.banks[15] = 0xFE;_MapRambo();
}

// *******************************************************************************************
//
//                                 The Front Far East copiers' : 6, 8, 17
//
// *******************************************************************************************

static void _WriteLowFFE(uint16_t address,uint8_t data) {
    const int32_t now = 0x10000 - CYCGet(&counter);                                 // It counts up.
    switch (address) {
        case 0x42FE: MAPMirror((data & 0x10) ? MIRROR_HIGH : MIRROR_LOW);break;
        case 0x42FF: MAPMirror((data & 0x10) ? MIRROR_HORIZONTAL : MIRROR_VERTICAL);break;
        case 0x4501: MCHMapperIRQ(0,false);CYCSet(&counter,CYCGet(&counter),false);break;
        case 0x4502: MCHMapperIRQ(0,false);CYCSet(&counter,0x10000 - ((now & 0xFF00) | data),counter.isOn);break;
        case 0x4503: MCHMapperIRQ(0,false);CYCSet(&counter,0x10000 - ((now & 0xFF) | (data << 8)),true);break;
        case 0x4504: case 0x4505: case 0x4506: case 0x4507: if (cartridge.mapper == 17) MAPPrg8(address & 3,data);break;
        default: if (address >= 0x4510 && address < 0x4518 && cartridge.mapper == 17) MAPChr1(address & 7,data);
    }
}
static void _WriteFFE(uint16_t address,uint8_t data) {
    if (cartridge.mapper == 6) { MAPPrg16(0,(data >> 2) & 15);MAPChr8(data & 3); }
    if (cartridge.mapper == 8) { MAPPrg16(0,data >> 3);MAPChr8(data & 7); }
}
static void _ResetFFE(void) {
    _Clear();CYCSet(&counter,0x10000,false);
    cartridge.hasFourScreens = false;MAPMirror(cartridge.isVertical ? MIRROR_VERTICAL : MIRROR_HORIZONTAL); // It has a register for that.
    if (cartridge.mapper == 6) MAPPrg16(1,7);
    if (cartridge.mapper == 8) MAPPrg16(1,1);
    if (cartridge.mapper == 17) MAPPrg32(-1);
}

const MAPPER mappersFamicom[] = {
    { 6,"FFE F4",_ResetFFE,_WriteFFE,_WriteLowFFE,NULL,_Finished,NULL },
    { 8,"FFE F3",_ResetFFE,_WriteFFE,_WriteLowFFE,NULL,_Finished,NULL },
    { 16,"Bandai FCG",_ResetFCG,_WriteFCG,_WriteLowFCG,_ReadLowFCG,_Finished,NULL },
    { 17,"FFE F8",_ResetFFE,_WriteFFE,_WriteLowFFE,NULL,_Finished,NULL },
    { 18,"Jaleco SS88006",_Clear,_Write18,NULL,NULL,_Event18,NULL },
    { 19,"Namco 163",_ResetNamco,_WriteNamco,_WriteLowNamco,_ReadLowNamco,_Finished,NULL },
    { 21,"VRC4",_ResetVRC4,_WriteVRC4,NULL,NULL,_VRCFull,NULL },
    { 22,"VRC2",_ResetVRC4,_WriteVRC4,NULL,NULL,_VRCFull,NULL },
    { 23,"VRC2, VRC4",_ResetVRC4,_WriteVRC4,NULL,NULL,_VRCFull,NULL },
    { 24,"VRC6",_ResetVRC6,_WriteVRC6,NULL,NULL,_VRCFull,NULL },
    { 25,"VRC2, VRC4",_ResetVRC4,_WriteVRC4,NULL,NULL,_VRCFull,NULL },
    { 26,"VRC6",_ResetVRC6,_WriteVRC6,NULL,NULL,_VRCFull,NULL },
    { 183,"VRC4 copy, ROM at $6000",_Reset183,_WriteVRC4,_WriteLow183,NULL,_VRCFull,NULL },
    { 27,"VRC4 copy",_ResetVRC4,_WriteVRC4,NULL,NULL,_VRCFull,NULL },
    { 32,"Irem G-101",_ResetVRC4,_Write32,NULL,NULL,NULL,NULL },
    { 33,"Taito TC0190",_ResetVRC4,_Write33,NULL,NULL,NULL,NULL },
    { 48,"Taito TC0690",_Reset48,_Write33,NULL,NULL,NULL,MMC3Wait },
    { 64,"Tengen RAMBO-1",_ResetRambo,_WriteRambo,NULL,NULL,_EventRambo,_WaitRambo },
    { 65,"Irem H3001",_Reset65,_Write65,NULL,NULL,_Finished,NULL },
    { 67,"Sunsoft 3",_Clear,_Write67,NULL,NULL,_Event67,NULL },
    { 68,"Sunsoft 4",_Clear,_Write68,NULL,NULL,NULL,NULL },
    { 69,"Sunsoft FME-7",_ResetFME7,_WriteFME7,NULL,NULL,_EventFME7,NULL },
    { 72,"Jaleco JF-17",_Clear,_Write72,NULL,NULL,NULL,NULL },
    { 73,"VRC3",_Clear,_WriteVRC3,NULL,NULL,_EventVRC3,NULL },
    { 75,"VRC1",_Clear,_WriteVRC1,NULL,NULL,NULL,NULL },
    { 77,"Irem LROG017",_Reset77,_Write77,NULL,NULL,NULL,NULL },
    { 78,"Irem 74HC161",NULL,_Write78,NULL,NULL,NULL,NULL },
    { 80,"Taito X1-005",_Reset80,NULL,_Write80,_Read80,NULL,NULL },
    { 82,"Taito X1-017",_Reset80,NULL,_Write80,_Read80,NULL,NULL },
    { 85,"VRC7",_ResetVRC7,_WriteVRC7,NULL,NULL,_VRCFull,NULL },
    { 86,"Jaleco JF-13",_Reset140,NULL,_Write86,NULL,NULL,NULL },
    { 87,"Jaleco JF-05",MAPLowNone,NULL,_Write87,NULL,NULL,NULL },
    { 89,"Sunsoft 2",NULL,_Write89,NULL,NULL,NULL,NULL },
    { 92,"Jaleco JF-19",_Reset92,_Write72,NULL,NULL,NULL,NULL },
    { 93,"Sunsoft 2, RAM",NULL,_Write93,NULL,NULL,NULL,NULL },
    { 97,"Irem TAM-S1",_Reset97,_Write97,NULL,NULL,NULL,NULL },
    { 101,"Jaleco JF-10",MAPLowNone,NULL,_Write87,NULL,NULL,NULL },
    { 140,"Jaleco JF-11",_Reset140,NULL,_Write140,NULL,NULL,NULL },
    { 151,"VRC1, VS.",_Clear,_WriteVRC1,NULL,NULL,NULL,NULL },
    { 153,"Bandai, 512K",_ResetFCG,_WriteFCG,NULL,NULL,_Finished,NULL },
    { 158,"Tengen 800037",_ResetRambo,_WriteRambo,NULL,NULL,_EventRambo,_WaitRambo },
    { 159,"Bandai, 24C01",_ResetFCG,_WriteFCG,NULL,_ReadLowFCG,_Finished,NULL },
    { 184,"Sunsoft 1",MAPLowNone,NULL,_Write184,NULL,NULL,NULL },
    { 207,"Taito X1-005",_Reset80,NULL,_Write80,_Read80,NULL,NULL },
    { 210,"Namco 175, 340",NULL,_Write210,NULL,NULL,NULL,NULL },
    { 0,NULL,NULL,NULL,NULL,NULL,NULL,NULL }
};
