// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_pads.c
//      Purpose :   The pads, the adapter for four, and the light gun
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A pad is a shift register : writing 1 then 0 to $4016 loads it, and each read gives a button, A first. After the 8 it is all 1s.
//      The adapter has the second pads after the first ones, and then 8 bits that say what it is.
//
//      The gun is in the second port. It says whether its trigger is pulled, and whether it sees light : the
//      television's, as the beam goes past where it points. That is a few lines long, so the time counts.
//
//      Nothing in most files says that a game is for the gun, so its cross is shown once the program reads one. A pad is read 8 bits at
//      a time (or 16 or 24, with the adapter for four), and the gun with one read more, or by itself : see _Count(). A sample being
//      played can spoil a read, and a careful program then does it again, but that is once in a hundred times.
//

#include "keyboard_module.h"
#include "usb_keycodes.h"
#include "nes_mapper.h"

typedef struct { uint8_t code,button; } KEYBUTTON;

static const KEYBUTTON arrows[] = {
    { KEY_LEFT,PAD_LEFT },{ KEY_RIGHT,PAD_RIGHT },{ KEY_UP,PAD_UP },{ KEY_DOWN,PAD_DOWN },
    { KEY_X,PAD_A },{ KEY_Z,PAD_B },{ KEY_SPACE,PAD_A },{ KEY_ENTER,PAD_START },{ KEY_TAB,PAD_SELECT },{ 0,0 }
};
static const KEYBUTTON letters[] = {
    { KEY_A,PAD_LEFT },{ KEY_D,PAD_RIGHT },{ KEY_W,PAD_UP },{ KEY_S,PAD_DOWN },
    { KEY_H,PAD_A },{ KEY_G,PAD_B },{ KEY_T,PAD_START },{ KEY_R,PAD_SELECT },{ 0,0 }
};
static const struct { const char *name;const KEYBUTTON *keys[2]; } layouts[PAD_LAYOUTS] = {
    { "Arrows 1, WASD 2",{ arrows,letters } },
    { "WASD 1, arrows 2",{ letters,arrows } },
    { "Not used",{ NULL,NULL } }
};

#define LIT_LINES       (24)                                                        // How long the gun sees it for
#define GUN_SCORE       (8)                                                         // For each time that $4017 is read as a gun is
#define GUN_SURE        (GUN_SCORE * 8)                                             // It is one. Each time that it isn't takes 1 off
#define GUN_READS       (512)                                                       // So many without loading the pads is waiting for light
#define BRIGHT          (0x20)                                                      // Colours from this up are, but for the blacks

static int layout = 0;
static uint8_t pads[PAD_PLAYERS],held[PAD_PLAYERS];                                 // From gamepads, and control.py
static uint8_t buttons[PAD_PLAYERS];                                                // All of them
static uint32_t shifter[2];
static bool isStrobe,isFour = false;
static int gunMode = PAD_GUN_AUTO;
static bool isGun = false,isPulled = false,isLit = false;
static int gunReads,gunScore;                                                       // Of $4017, since the pads were loaded
static int aimX = -1,aimY = -1;
static uint32_t litAt;

void PADReset(void) { isStrobe = false;shifter[0] = shifter[1] = 0xFFFFFF00;isLit = false;gunReads = gunScore = 0; }
void PADSetGamepad(int n,uint8_t b) { pads[n & 3] = b; }
void PADHold(int n,uint8_t b) { held[n & 3] = b; }
void PADSetKeys(int n) { layout = n; }
int PADGetKeys(void) { return layout; }
const char *PADKeysName(int n) { return layouts[n].name; }
void PADSetFour(int on) { isFour = on != 0; }
int PADGetFour(void) { return isFour; }
void PADSetGun(int mode) { gunMode = mode;isGun = false; }
int PADGetGun(void) { return gunMode; }
bool KEEPINRAM(PADIsGunUsed)(void) { return isGun; }

void PADAim(int x,int y,bool pulled) {
    if (gunMode == PAD_GUN_NONE) return;
    if (pulled || x >= 0) isGun = true;
    aimX = x;aimY = y;isPulled = pulled;
}
void KEEPINRAM(PADCross)(int16_t *x,int16_t *y) {
    *x = (isGun && (gunMode == PAD_GUN_CROSS || gunScore >= GUN_SURE)) ? aimX : -1;*y = aimY;
}

/**
 * @brief      A pad can't be pushed left and right, or up and down. A keyboard can.
 */
static uint8_t _Possible(uint8_t b) {
    if ((b & (PAD_LEFT | PAD_RIGHT)) == (PAD_LEFT | PAD_RIGHT)) b &= ~(PAD_LEFT | PAD_RIGHT);
    if ((b & (PAD_UP | PAD_DOWN)) == (PAD_UP | PAD_DOWN)) b &= ~(PAD_UP | PAD_DOWN);
    return b;
}

void PADUpdate(void) {
    for (int n = 0;n < PAD_PLAYERS;n++) {
        uint8_t keys = 0;
        if (n < 2) for (const KEYBUTTON *k = layouts[layout].keys[n];k != NULL && k->code != 0;k++) if (KBDIsUSBKeyDown(k->code)) keys |= k->button;
        buttons[n] = _Possible(pads[n] | held[n] | keys);
    }
    if (cartridge.isArcade) ARCUpdate(buttons);
}

static void _Load(void) {
    for (int port = 0;port < 2;port++) {
        shifter[port] = buttons[port] | 0xFFFFFF00;
        if (isFour) shifter[port] = buttons[port] | (buttons[port + 2] << 8) | ((port == 0) ? 0x080000 : 0x040000) | 0xFF000000; // The 4th of 8 bits, or the 3rd
    }
}

/**
 * @brief      The pads are to be loaded again. Were the last reads of $4017 for a gun ? Once it is sure, it stays so until a reset.
 */
static void _Count(void) {
    if (gunScore < GUN_SURE) {
        if ((gunReads & 7) != 0) gunScore += GUN_SCORE; else if (gunReads != 0 && gunScore > 0) gunScore--;
    }
    gunReads = 0;
}

void PADWrite(uint8_t data) {
    if (isStrobe) _Load();
    if (!isStrobe && (data & 1)) _Count();
    isStrobe = (data & 1) != 0;
    if (isStrobe) _Load();
}

uint8_t PADRead(int port,uint32_t now) {
    if (isStrobe) _Load();
    uint8_t data = shifter[port] & 1;
    if (!isStrobe) shifter[port] = (shifter[port] >> 1) | 0x80000000;
    if (port == 1 && ++gunReads == GUN_READS) { gunReads = 0;if (gunScore < GUN_SURE) gunScore += GUN_SCORE; }
    if (port == 1 && isGun) {
        MCHSyncPicture();
        const REGION *r = MCHRegion();
        const uint32_t lit = LIT_LINES * PPU_DOTS * r->dotTime / r->cycleTime;
        data = (data & 1) | (isPulled ? 0x10 : 0) | ((isLit && now - litAt < lit) ? 0 : 0x08);
    }
    return cartridge.isArcade ? ARCRead(port,data) : data;
}

/**
 * @brief      The picture chip has done a line. Look at 5 pixels where the gun points, in this and the two on either side.
 */
void KEEPINRAM(PADSeeLine)(int line) {
    if (line == 0) isLit = isLit && a03.cycle - litAt < 10000;
    if (aimX < 0 || line < aimY - 2 || line > aimY + 2) return;
    for (int x = aimX - 2;x <= aimX + 2;x++) {
        if (x < 0 || x >= MCH_WIDTH) continue;
        const int c = (ppu.isWide ? ppu.wide[x] : ppu.colours[ppu.pixels[x]]) & 0x3F;
        if (c >= BRIGHT && (c & 15) < 13) { isLit = true;litAt = MCHCycleOf(ppu.at);return; }
    }
}
