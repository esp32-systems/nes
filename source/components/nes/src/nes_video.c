// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_video.c
//      Purpose :   Drawing the picture on the display
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine fills in a row and queues it. A task on core 1 makes the display's lines from it. The PC does it at once. A row the
//      same as it was in the last frame isn't drawn. (The queue is from sam-coupe's sam_video.c.)
//
//      256 x 240 is shown 3 lines for a row, all of the display's height. A television's pixels are wider than they are high, 8 to 7 : 7 of
//      the display's for every 2 is about that.
//

#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include "common_module.h"
#include "display_module.h"
#include "nes_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define SCALE           (3)                                                         // Lines for a row
#define EDGE            (8)                                                         // Rows that can be hidden
#define CROSS_COLOUR    (0xFF4040)

static const struct { const char *name;int width; } shapes[VID_SHAPES] = {
    { "Square pixels",768 },{ "Television's",896 },{ "All the width",1280 }
};

static volatile bool redraw = true;                                                 // The next frame, all of it
static volatile int wanted = 0,wantedEdges = 0;
static int shape = 0,edges = 0;
static MCHLINE *seen;                                                               // What is on the display
static uint32_t colours[VID_COLOURS];                                               // As the display has them : blue, green, red

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

/**
 * @brief      The cartridge has changed : a VS. System's has colours of its own.
 */
void VIDMakeColours(void) {
    static int made = -1;
    if (made == 0 && !cartridge.isArcade) return;
    made = cartridge.isArcade;
    VIDMakePalette();
    for (int i = 0;i < VID_COLOURS;i++) colours[i] = (nesPalette[i][0] << 16) | (nesPalette[i][1] << 8) | nesPalette[i][2];
    redraw = true;
}

/**
 * @brief      4 of the display's pixels, in 3 words
 */
#define PACK(to,a,b,c,d)    { (to)[0] = (a) | ((b) << 24);(to)[1] = ((b) >> 8) | ((c) << 16);(to)[2] = ((c) >> 16) | ((d) << 8);(to) += 3; }
#define BETWEEN(a,b)        ((((a) & 0xFEFEFE) >> 1) + (((b) & 0xFEFEFE) >> 1))

/**
 * @brief      A row, as wide as the shape says. table is what a pixel's number is.
 */
#define DRAW(type,pixels) {                                                                                 \
    const type *p = pixels;                                                                                 \
    if (shape == 0) for (int x = 0;x < MCH_WIDTH;x += 4,p += 4) {                                           \
        const uint32_t a = table[p[0]],b = table[p[1]],c = table[p[2]],d = table[p[3]];                     \
        PACK(to,a,a,a,b);PACK(to,b,b,c,c);PACK(to,c,d,d,d);                                                 \
    } else if (shape == 1) for (int x = 0;x < MCH_WIDTH;x += 8,p += 8) {                                    \
        const uint32_t a = table[p[0]],b = table[p[1]],c = table[p[2]],d = table[p[3]];                     \
        const uint32_t e = table[p[4]],f = table[p[5]],g = table[p[6]],h = table[p[7]];                     \
        PACK(to,a,a,a,BETWEEN(a,b));PACK(to,b,b,b,c);PACK(to,c,c,BETWEEN(c,d),d);PACK(to,d,d,e,e);          \
        PACK(to,e,BETWEEN(e,f),f,f);PACK(to,f,g,g,g);PACK(to,BETWEEN(g,h),h,h,h);                           \
    } else for (int x = 0;x < MCH_WIDTH;x += 4,p += 4) {                                                    \
        const uint32_t a = table[p[0]],b = table[p[1]],c = table[p[2]],d = table[p[3]];                     \
        PACK(to,a,a,a,a);PACK(to,a,b,b,b);PACK(to,b,b,c,c);PACK(to,c,c,c,d);PACK(to,d,d,d,d);               \
    } }

/**
 * @brief      The gun's cross : what is between its arms is seen.
 */
static void _Cross(uint8_t *buffer,int left,const MCHLINE *l) {
    const int width = shapes[shape].width,away = abs(l->row - l->crossY);
    for (int x = l->crossX - 5;x <= l->crossX + 5;x++) {
        const int across = abs(x - l->crossX);
        if (x < 0 || x >= MCH_WIDTH || !((away == 0 && across >= 2) || (across == 0 && away >= 2))) continue;
        for (int i = x * width / MCH_WIDTH;i < (x + 1) * width / MCH_WIDTH;i++) {
            uint8_t *p = buffer + (left + i) * DSP_BYTES_PER_PIXEL;
            p[0] = CROSS_COLOUR & 0xFF;p[1] = (CROSS_COLOUR >> 8) & 0xFF;p[2] = CROSS_COLOUR >> 16;
        }
    }
}

/**
 * @brief      Draw a row, if it isn't what is there already.
 */
static void KEEPINRAM(_Do)(const MCHLINE *l) {
    static bool all = false;
    if (l->row == 0) { all = redraw;redraw = false;shape = wanted;edges = wantedEdges; }
    const int size = l->isWide ? sizeof(MCHLINE) : offsetof(MCHLINE,colours) + sizeof(l->colours);
    if (!all && memcmp(&seen[l->row],l,size) == 0) return;
    memcpy(&seen[l->row],l,size);
    uint8_t *buffer = DSPRowBuffer();
    const int width = shapes[shape].width,left = (DSP_WIDTH - width) / 2;
    uint32_t *to = (uint32_t *)(buffer + left * DSP_BYTES_PER_PIXEL);               // (They all start on a word.)
    if (edges && (l->row < EDGE || l->row >= MCH_ROWS - EDGE)) memset(to,0,width * DSP_BYTES_PER_PIXEL);
    else if (l->isWide) { const uint32_t *table = colours;DRAW(uint16_t,l->wide); }
    else {
        uint32_t table[32];
        for (int i = 0;i < 32;i++) table[i] = colours[l->colours[i]];
        DRAW(uint8_t,l->pixels);
    }
    if (l->crossX >= 0) _Cross(buffer,left,l);
    DSPRowOutput(buffer,left * DSP_BYTES_PER_PIXEL,width * DSP_BYTES_PER_PIXEL,(DSP_HEIGHT - MCH_ROWS * SCALE) / 2 + l->row * SCALE,SCALE);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static MCHLINE line;
static bool _QueueInitialise(void) { return true; }
MCHLINE *VIDNextLine(void) { return &line; }
void VIDLine(void) { _Do(&line); }
bool VIDReady(void) { return true; }
void VIDFlush(void) { }

#else

#define JOBS            (256)                                                       // More than a frame, and a power of 2
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (4)                                                         // Below the sound's and USB's, above the sound processor's

static MCHLINE *jobs;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) { _Do(&jobs[taken % JOBS]);SET(taken,taken + 1); }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

MCHLINE *KEEPINRAM(VIDNextLine)(void) {
    if (added - GET(taken) >= JOBS) { _Wake();while (added - GET(taken) >= JOBS) { } }
    return &jobs[added % JOBS];
}

void KEEPINRAM(VIDLine)(void) {
    const int row = jobs[added % JOBS].row;
    SET(added,added + 1);
    if (row == MCH_ROWS - 1 || added - GET(taken) >= WAKE_AT) _Wake();
}

bool KEEPINRAM(VIDReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (!VIDReady()) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = _Allocate(JOBS * sizeof(MCHLINE));
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(VIDFlush);
    return true;
}

#endif

bool VIDInitialise(void) {
    seen = _Allocate(MCH_ROWS * sizeof(MCHLINE));
    VIDMakeColours();
    return seen != NULL && _QueueInitialise();
}

void VIDRedraw(void) { redraw = true; }

static void _Clear(void) {
    redraw = true;
    if (DSPGetFrameBuffer() != NULL) { DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT); }
}

int VIDGetShape(void) { return wanted; }
const char *VIDShapeName(int n) { return shapes[n].name; }
void VIDSetShape(int n) { if (n != wanted) { wanted = n;_Clear(); } }
int VIDGetEdges(void) { return wantedEdges; }
void VIDSetEdges(int hidden) { if (hidden != wantedEdges) { wantedEdges = hidden;redraw = true; } }

bool VIDWhere(int x,int y,int *column,int *row) {
    const int width = shapes[wanted].width;
    x -= (DSP_WIDTH - width) / 2;y -= (DSP_HEIGHT - MCH_ROWS * SCALE) / 2;
    if (x < 0 || x >= width || y < 0 || y >= MCH_ROWS * SCALE) return false;
    *column = x * MCH_WIDTH / width;*row = y / SCALE;
    return true;
}
