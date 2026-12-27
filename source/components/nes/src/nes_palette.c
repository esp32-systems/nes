// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_palette.c
//      Purpose :   The picture chip's colours, worked out
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A colour is a square wave between two voltages. Bits 4 and 5 choose the voltages, and bits 0 to 3 where in the
//      12 parts of the colour carrier's cycle it is high (0 always is, 13 never). An emphasis bit makes a third of the cycle lower.
//      Here that signal is decoded as a television does : its average is the brightness, and what is in step with the carrier the colour.
//      The voltages are those measured by nesdev.org's people.
//

#include <math.h>
#include "nes_mapper.h"

uint8_t nesPalette[VID_COLOURS][3];

static const float lows[4] = { 0.350f,0.518f,0.962f,1.550f },highs[4] = { 1.094f,1.506f,1.962f,1.962f };
#define BLACK           (0.518f)
#define WHITE           (1.962f)
#define ATTENUATION     (0.746f)
#define SATURATION      (0.75f)
#define GAMMA           (2.2f / 2.2f)

static uint8_t _Byte(float v) {
    v = (v < 0.0f) ? 0.0f : (v > 1.0f) ? 1.0f : v;
    return powf(v,GAMMA) * 255.0f + 0.5f;
}

void VIDMakePalette(void) {
    if (cartridge.isArcade) { ARCMakePalette(nesPalette);return; }
    for (int n = 0;n < VID_COLOURS;n++) {
        const int hue = n & 15,level = (hue > 13) ? 1 : (n >> 4) & 3,emphasis = n >> 6;
        const float high = (hue > 12) ? lows[level] : highs[level],low = (hue == 0) ? highs[level] : lows[level];
        float y = 0.0f,i = 0.0f,q = 0.0f;
        for (int p = 0;p < 12;p++) {
            #define IN(h)   ((((h) + p) % 12) < 6)
            float v = IN(hue) ? high : low;
            if (((emphasis & 1) && IN(0)) || ((emphasis & 2) && IN(4)) || ((emphasis & 4) && IN(8))) v *= ATTENUATION;
            v = (v - BLACK) / (WHITE - BLACK) / 12.0f;
            const float angle = 3.14159265f * (p + 4.0f) / 6.0f;
            y += v;i += v * cosf(angle) * 2.0f * SATURATION;q += v * sinf(angle) * 2.0f * SATURATION;
        }
        nesPalette[n][0] = _Byte(y + 0.956f * i + 0.619f * q);
        nesPalette[n][1] = _Byte(y - 0.272f * i - 0.647f * q);
        nesPalette[n][2] = _Byte(y - 1.106f * i + 1.703f * q);
    }
}
