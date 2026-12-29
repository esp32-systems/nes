// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys for the emulator itself, gamepads, and starting cartridges
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Ctrl-Escape     Turn it off and on
//      Ctrl-F1         The reset button
//      Ctrl-F12        Turbo
//
//      The NES's A is a gamepad's bottom or right button, and its B the left or top one. The mouse is the light gun.
//
//      -press is for tests : "60:s 70:- 100:ra/l" holds player 1's start from frame 60 to 70, then right and A from frame 100,
//      when player 2 has left. The letters are a b t (select) s u d l r.
//

#include <stdlib.h>
#include <string.h>
#include "nes.h"
#include "nes_module.h"
#include "usb_keycodes.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "a03_debugger.h"
#endif

#define CTRL            (0x11)                                                      // Either
#define DEAD            (64)                                                        // A stick this near its middle is there

static volatile bool powerWanted = false,resetWanted = false,turboWanted = false;
static const char *presses = NULL;                                                  // What is left of -press

static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {               // (This is in the keyboard's task.)
    if (!isDown || MENKey(code)) return;
    #ifdef CPU_DEBUGGER
    DBGKeyPressed(code);
    #endif
    if (code == KEY_ESC && (modifiers & CTRL)) powerWanted = true;
    if (code == KEY_F1 && (modifiers & CTRL)) resetWanted = true;
    if (code == KEY_F12 && (modifiers & CTRL)) turboWanted = true;
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

bool INPStartFile(const char *name) {
    if (!CARInsert(name)) return false;
    MCHPower();
    return true;
}

static const char letters[] = "abtsudlr";                                           // PAD_xxx, from bit 0

bool INPSetPresses(const char *text) {
    for (const char *p = text;*p != '\0';) {
        if (strtol(p,(char **)&p,10) < 0 || *p++ != ':') return false;
        p += strspn(p,"abtsudlr/-");
        if (*p != '\0' && *p++ != ' ') return false;
    }
    presses = text;
    return true;
}

void INPFrame(uint32_t frame) {
    while (presses != NULL && *presses != '\0') {
        char *p;
        if (frame < strtoul(presses,&p,10)) return;
        uint8_t held[PAD_PLAYERS] = { 0 };
        int n = 0;
        for (p++;*p != '\0' && *p != ' ';p++) {
            if (*p == '/' && n < PAD_PLAYERS - 1) n++;
            const char *letter = strchr(letters,*p);
            if (letter != NULL) held[n] |= 1 << (letter - letters);
        }
        for (int i = 0;i < PAD_PLAYERS;i++) PADHold(i,held[i]);
        presses = (*p == ' ') ? p + 1 : p;
    }
}

/**
 * @brief      The mouse points the gun, and any of its buttons is the trigger. The gun is there from when it first moves.
 */
static void _Gun(void) {
    static int lastX = 0,lastY = 0,lastButtons = 0,pointX = DSP_WIDTH / 2,pointY = DSP_HEIGHT / 2;
    static bool isKnown = false;
    int32_t px,py,buttons;
    int x,y,column,row;
    HIDGetMouseStatus(&px,&py,&buttons);
    if (HIDGetPointer(&x,&y)) { pointX = x;pointY = y; }
    else if (HIDGetMouseMovement(&px,&py)) {
        x = px;y = py;
        if (isKnown) { pointX += x - lastX;pointY += y - lastY; }
        pointX = (pointX < 0) ? 0 : (pointX >= DSP_WIDTH) ? DSP_WIDTH - 1 : pointX;
        pointY = (pointY < 0) ? 0 : (pointY >= DSP_HEIGHT) ? DSP_HEIGHT - 1 : pointY;
    } else return;
    const bool isMoved = isKnown && (x != lastX || y != lastY || buttons != lastButtons);
    isKnown = true;lastX = x;lastY = y;lastButtons = buttons;
    if (!isMoved) return;
    if (!VIDWhere(pointX,pointY,&column,&row)) column = row = -1;                   // (Off it : games that want that see no light.)
    PADAim(column,row,buttons != 0);
}

void INPUpdate(void) {
    for (int i = 0;i < PAD_PLAYERS;i++) {
        const HIDGAMEPAD *p = HIDReadGamepad(i);
        uint8_t bits = 0;
        if (p != NULL && p->connected) {
            const int x = (p->dx != 0) ? p->dx * 128 : p->lx,y = (p->dy != 0) ? p->dy * 128 : p->ly;
            bits = ((x < -DEAD) ? PAD_LEFT : 0) | ((x > DEAD) ? PAD_RIGHT : 0) | ((y < -DEAD) ? PAD_UP : 0) | ((y > DEAD) ? PAD_DOWN : 0) |
                   ((p->buttons & (HIDPAD_A | HIDPAD_B)) ? PAD_A : 0) | ((p->buttons & (HIDPAD_X | HIDPAD_Y)) ? PAD_B : 0) |
                   ((p->buttons & HIDPAD_VIEW) ? PAD_SELECT : 0) | ((p->buttons & HIDPAD_MENU) ? PAD_START : 0);
        }
        PADSetGamepad(i,bits);
    }
    if (turboWanted) { turboWanted = false;MCHSetTurbo(!MCHGetTurbo()); }
    _Gun();
    if (powerWanted) { powerWanted = false;MCHPower(); }
    if (resetWanted) { resetWanted = false;MCHReset(); }
}
