// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   NES emulator
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Options, on the PC :
//
//          -start <file>       A cartridge (.nes, or a .zip with one in it) on the storage
//          -load <file>        One from the PC
//          -region <r>         auto, ntsc, pal or dendy
//          -shape <n>          0 square pixels, 1 a television's, 2 all the width
//          -edges              Hide the 8 rows at the top and the bottom
//          -sprites            All the sprites in a line, not only 8
//          -four               The adapter for four players
//          -turbo              As fast as it can go
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -press <buttons>    Hold gamepads' buttons from given frames : see input.c
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -dump <file>        Save the 64K that the processor sees when it closes
//          -dumpppu <file>     Save the picture chip's 16K, and its 256 bytes of sprites
//          -samples <file>     Save the sound : 16 bits, two channels, 48000Hz
//          -debug              Start stopped, in the debugger (Scroll Lock)
//

#include "nes.h"
#include "nes_module.h"
#include "control_module.h"
#include "network_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "a03_debugger.h"
#endif
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define FLAT_OUT_US     (14000)
#define REPORT_FRAMES   (500)
#define MOST_LOADED     (8 * 1024 * 1024)

static int speed = -1;
static FILE *samples = NULL;                                                        // -samples
static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL,*dumpPictureFile = NULL;
static const char *loadFile = NULL,*startFile = NULL;

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (strcmp(option,"-turbo") == 0) MCHSetTurbo(true);
        if (strcmp(option,"-edges") == 0) VIDSetEdges(true);
        if (strcmp(option,"-sprites") == 0) MCHSetUnlimited(true);
        if (strcmp(option,"-four") == 0) PADSetFour(true);
        if (value == NULL) continue;
        if (strcmp(option,"-shape") == 0 && atoi(value) >= 0 && atoi(value) < VID_SHAPES) VIDSetShape(atoi(value));
        if (strcmp(option,"-region") == 0) {
            static const char *const names[MCH_REGIONS + 1] = { "ntsc","pal","dendy","auto" };
            for (int r = 0;r <= MCH_REGIONS;r++) if (strcasecmp(value,names[r]) == 0) MCHSetRegion(r);
        }
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-dumpppu") == 0) dumpPictureFile = value;
        if (strcmp(option,"-press") == 0 && !INPSetPresses(value)) LOG("-press %s makes no sense",value);
        if (strcmp(option,"-load") == 0) loadFile = value;
        if (strcmp(option,"-start") == 0) startFile = value;
        if (strcmp(option,"-samples") == 0) samples = fopen(value,"wb");
    }
}

/**
 * @brief      -load : a cartridge from the PC. What it saves is on the storage.
 */
static bool _Load(void) {
    FILE *f = fopen(loadFile,"rb");
    uint8_t *data = (f == NULL) ? NULL : malloc(MOST_LOADED);
    const int size = (data == NULL) ? 0 : (int)fread(data,1,MOST_LOADED,f);
    if (f != NULL) fclose(f);
    if (size == 0) { free(data);LOG("%s can't be loaded",loadFile);return false; }
    const char *name = strrchr(loadFile,'/');
    char where[FS_MAXFILENAMESIZE+1];
    snprintf(where,sizeof(where),"/%s",(name == NULL) ? loadFile : name + 1);
    const bool ok = CARInsertData(where,data,size);
    free(data);
    return ok;
}

static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    VIDRedraw();MCHRunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(MCHPeek(a),f);
    return fclose(f) == 0;
}

static bool _SavePictureMemory(void) {
    FILE *f = fopen(dumpPictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpPictureFile);return false; }
    MCHSyncPicture();
    for (int a = 0;a < 0x4000;a++) fputc(PPUPeek(a),f);
    fwrite(ppu.oam,1,256,f);
    return fclose(f) == 0;
}

static void _SaveSamples(void) {                                                    // -samples : a frame's
    static int16_t buffer[2 * 2048];
    for (int count = 1;count > 0;) { count = AUDTake(buffer,2048);fwrite(buffer,4,count,samples); }
}

int MAINPROGRAM(void) {
    STGInitialise();
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    NETInitialise();
    if (!MCHInitialise()) { LOG("Not enough memory");return 1; }
    const bool hasSound = AUDInitialise(SNDGetSampleFrequency());
    INPInitialise();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);
    #endif
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (hasSound && samples == NULL) SNDSetSource(AUDFill);
    if (loadFile != NULL && !_Load()) { LOG("%s can't be used : %s",loadFile,CARProblem());return 1; }
    if (startFile != NULL && !CARInsert(startFile)) { LOG("%s can't be started : %s",startFile,CARProblem());if (framesWanted != 0) return 1; }
    MCHPower();
    if (!cartridge.isIn && framesWanted == 0) MENChooseCartridge();
    if (speed >= 0) MCHSetSpeed(speed);
    LOG("NES started");
    MCHSTATISTICS *s = MCHGetStatistics(),last = *s;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        CTLUpdate();
        if (CTLHasNewCartridge()) MENClose();
        if (MENUpdate()) { COMUpdate();continue; }
        INPUpdate();
        while (MCHUpdate()) {
            INPFrame(s->frames);
            if (samples != NULL) _SaveSamples();
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (s->frames % REPORT_FRAMES == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of %d drawn, %dus out of step",
                    (int)((s->busy - last.busy) * 100 / ((uint64_t)REPORT_FRAMES * MCHFrameTime())),
                    (int)(s->drawn - last.drawn),REPORT_FRAMES,s->outOfStep);
                last = *s;
            }
            if (enough || (MCHGetSpeed() != 0 && !MCHGetTurbo()) || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    CARSave();
    if (samples != NULL) fclose(samples);
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    if (dumpPictureFile != NULL && !_SavePictureMemory()) return 1;
    return 0;
}
