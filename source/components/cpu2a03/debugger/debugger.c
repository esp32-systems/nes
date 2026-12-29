// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   2A03 debugger : keys, running, stopping, stepping and breakpoints.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Running, the CPU runs at full speed. The breakpoint and the step over address are in
//      a03.breakAddress[] : it stops before running either. Scroll Lock is checked between
//      calls of A03Execute() (a frame's worth). Stopped, A03Execute() waits here
//      (keeping the display, USB and keys going) until it is told to step or run.
//
//          Scroll Lock Stop (running), and show the debugger ; stopped, run
//          F5, ESC     Run
//          F7          Step one instruction
//          F8          Step over a JSR
//          F9          Breakpoint at the top of the disassembly (again : none)
//          F2          The disassembly back to the PC
//          F1          Reset the machine
//          F3          The memory as the processor sees it, or the machine's pages. F4, F6 : the one before, after
//          Up, Down    The memory a screenful back, or on
//          0-9 A-F     The disassembly's address ; with SHIFT or CTRL, the memory's
//          TAB         Held, shows the machine's display
//

#include "common_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "cpu2a03.h"
#include "a03_debugger.h"
#include "debugger_local.h"


DEBUGGERSTATE dbg = {
    .running = true,
    .page = -1,
    .breakpoint = -1,
    .stepBreakpoint = -1
};

uint8_t (*dbgPeek)(uint16_t address) = NULL;
DBGINFOFUNCTION dbgInfo = NULL;
static void (*machineReset)(void) = NULL;
static uint8_t (*pageRead)(int page,uint16_t offset) = NULL;                        // The machine's pages (DBGSetPages())
static int pageCount = 0,pageShown = 0;
static void (*idle)(void) = NULL;

static bool startStopped = false,started = false;
static bool stepRequest = false,resetRequest = false,runRequest = false;
static bool runOnRelease = false;                                                   // Run when the key that asked is up.
static uint32_t lastKeyCheck,lastDraw;
uint32_t dbgFrameStart = 0;                                                         // The cycle its frame began at
static volatile bool pressed[256];                                                  // Since they were last looked at : DBGKeyPressed()
static bool hit[256];                                                               // Those that were, at this look

/**
 * @brief      The machine's part : reading memory, its own lines, and resetting it.
 */
void DBGSetMachine(uint8_t (*peek)(uint16_t address),DBGINFOFUNCTION info,void (*reset)(void)) {
    dbgPeek = peek;dbgInfo = info;machineReset = reset;
}

/**
 * @brief      The machine's memory in pages, for the dump to show.
 *
 * @param[in]  read   Reads a page
 * @param[in]  pages  How many there are
 * @param[in]  first  The one shown first
 */
void DBGSetPages(uint8_t (*read)(int page,uint16_t offset),int pages,int first) {
    pageRead = read;pageCount = pages;pageShown = first;
}

/**
 * @return     A byte for the memory dump.
 */
uint8_t DBGReadData(uint16_t address) {
    return (dbg.page >= 0) ? pageRead(dbg.page,address) : dbgPeek(address);
}

void DBGSetIdle(void (*function)(void)) { idle = function; }

void DBGStartStopped(void) {
    startStopped = true;
}

bool DBGIsShowing(void) {
    return dbg.showing;
}

bool DBGIsStopped(void) {
    return !dbg.running;
}

// *******************************************************************************************
//
//                                  Running and stopping
//
// *******************************************************************************************

static void _SetBreaks(bool on) {
    a03.breakAddress[0] = on ? dbg.breakpoint : -1;a03.breakAddress[1] = on ? dbg.stepBreakpoint : -1;
    a03.hasBreaks = a03.breakAddress[0] >= 0 || a03.breakAddress[1] >= 0;
}

static void _Redraw(void) {
    DBGDrawScreen();
    DBGPlatformShow();
    lastDraw = COMClock();
}

/**
 * @brief      Stop : sound off, the screen showing the PC.
 */
static void _Stop(void) {
    _SetBreaks(false);
    dbg.running = false;
    dbg.stepBreakpoint = -1;
    dbg.codeAddress = a03.pc;
    DBGPlatformSound(false);
    dbg.showing = true;
    for (int i = 0;i < 256;i++) pressed[i] = false;                                 // (Those were for the machine.)
    _Redraw();
}

/**
 * @brief      One instruction (and an interrupt before it, if there is one).
 */
static void _StepOne(void) {
    _SetBreaks(false);
    a03.single = 2;
    A03Execute();
}

/**
 * @brief      Run (F5, or stepping over). If the PC is on a breakpoint, that instruction is
 *             run first.
 */
static void _Run(void) {
    if (a03.pc == dbg.breakpoint || a03.pc == dbg.stepBreakpoint) _StepOne();
    _SetBreaks(true);
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformShow();
    DBGPlatformSound(true);
}

/**
 * @brief      Where step over stops : after a JSR at the address, else -1 (it is just a step).
 */
int DBGStepOverAddress(uint16_t address) {
    const uint8_t op = dbgPeek(address);
    return (op == 0x20) ? (uint16_t)(address + 3) : -1;
}

// *******************************************************************************************
//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};

/**
 * @brief      A key has been pressed. (This is in the keyboard's task.) It is kept until the debugger looks, so one that is
 *             let go again before that isn't missed.
 *
 * @param[in]  code  Its USB code
 */
void DBGKeyPressed(uint8_t code) { pressed[code] = true; }

/**
 * @brief      Take the keys pressed since last time, into hit[].
 */
static void _TakeKeys(void) {
    for (int i = 0;i < 256;i++) {
        hit[i] = pressed[i];
        if (hit[i]) pressed[i] = false;
    }
}

/**
 * @brief      Check the keys (at most once a millisecond), acting on those that have gone
 *             down.
 */
static void _Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256];
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    _TakeKeys();
    #define PRESSED(k)  (hit[k])
    bool changed = false;
    if (dbg.running) {
        if (PRESSED(KEY_SCROLLLOCK)) _Stop();
    } else {
        if (PRESSED(KEY_F1)) resetRequest = true;
        for (int i = 0;i < 16;i++) {                                                // Hex digits into the code address,
            if (PRESSED(hexKeys[i])) {                                              // with SHIFT or CTRL the data address.
                bool data = KBDIsKeyDown(KBD_MODIFIER);
                uint16_t *a = data ? &dbg.dataAddress : &dbg.codeAddress;
                *a = (uint16_t)((*a << 4) | i);
                changed = true;
            }
        }
        if (PRESSED(KEY_F3) && pageRead != NULL) {
            dbg.page = (dbg.page < 0) ? pageShown : -1;changed = true;
        }
        if (dbg.page >= 0 && (PRESSED(KEY_F4) || PRESSED(KEY_F6))) {
            pageShown = dbg.page = (dbg.page + (PRESSED(KEY_F6) ? 1 : pageCount - 1)) % pageCount;changed = true;
        }
        if (PRESSED(KEY_UP)) { dbg.dataAddress -= MEMORY_SHOWN;changed = true; }
        if (PRESSED(KEY_DOWN)) { dbg.dataAddress += MEMORY_SHOWN;changed = true; }
        if (PRESSED(KEY_F2)) { dbg.codeAddress = a03.pc;changed = true; }
        if (PRESSED(KEY_F5) || PRESSED(KEY_ESC) || PRESSED(KEY_SCROLLLOCK)) runOnRelease = true;
        if (runOnRelease && !keys[KEY_F5] && !keys[KEY_ESC] && !keys[KEY_SCROLLLOCK]) {
            runOnRelease = false;runRequest = true;                                 // Run once the key is up, so the
        }                                                                           // program doesn't see it.
        if (PRESSED(KEY_F7)) stepRequest = true;
        if (PRESSED(KEY_F8)) {
            dbg.stepBreakpoint = DBGStepOverAddress(a03.pc);
            if (dbg.stepBreakpoint < 0) stepRequest = true; else runRequest = true;
        }
        if (PRESSED(KEY_F9)) {
            dbg.breakpoint = (dbg.breakpoint == dbg.codeAddress) ? -1 : dbg.codeAddress;
            changed = true;
        }
        bool showing = !keys[KEY_TAB];                                              // TAB held : the display.
        if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    }
    if (changed) _Redraw();
}

// *******************************************************************************************
//
//                                      A03Execute()
//
// *******************************************************************************************

/**
 * @brief      A03Execute(), under the debugger. Stopped, it waits here.
 *
 * @return     false if the application is being closed.
 */
bool DBGExecute(void) {
    if (!started) {
        started = true;
        DBGPlatformStart();
        _SetBreaks(true);
        if (startStopped) _Stop();
    }
    _Keys();
    while (true) {
        if (resetRequest) {                                                         // F1
            resetRequest = false;
            if (machineReset != NULL) machineReset();
            dbg.codeAddress = a03.pc;
            _Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {
            runRequest = false;
            _Run();
            break;
        }
        if (stepRequest) {
            stepRequest = false;
            _StepOne();
            dbg.codeAddress = a03.pc;
            _Redraw();
            return true;
        }
        if (!COMAppRunning()) return false;                                         // Closed : let the application end.
        COMUpdate();
        if (idle != NULL) idle();
        _Keys();
        if (COMClock() - lastDraw >= 100) _Redraw();
    }
    A03Execute();
    if (a03.breakHit) {
        a03.breakHit = false;
        _Stop();
    }
    return true;
}

/**
 * @brief      A frame begins : the cycles shown are counted from here.
 */
void DBGNewFrame(void) { dbgFrameStart = a03.cycle; }

/**
 * @brief      The CPU has been reset, which forgets the breakpoints.
 */
void DBGAfterReset(void) { _SetBreaks(dbg.running); }
