// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      apu_sound.c
//      Purpose :   The 2A03's five channels
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is asked for the level over a few cycles (about 9), again and again. Each channel says what its average was in
//      them, in sixteenths, so a high note isn't lost between two samples. Then they are mixed as the chip's resistors do,
//      which isn't by adding : the two pulses are one table, and the other three another.
//

#include <string.h>
#include <math.h>
#include "common_module.h"
#include "apu2a03_module.h"

typedef struct { bool isStarting,isConstant,loops;uint8_t period,left,level; } ENVELOPE;
typedef struct {
    ENVELOPE envelope;
    uint8_t length;
    bool isHalted,isEnabled;
    int period,left;                                                                // Of a step : $4002 and $4003's, and cycles left of it
    int step;
    uint8_t duty,sweep,sweepLeft;                                                   // $4001
    bool isSweepStarting;
    int complement;                                                                 // The first goes down one further
    bool isHeard;
} PULSE;

static PULSE pulses[2];
static struct { uint8_t length,control,linear;bool isEnabled,isReloading;int period,left,step; } triangle;
static struct { ENVELOPE envelope;uint8_t length;bool isHalted,isEnabled,isShort;int period,left;uint32_t shifter; } noise;
static struct { int period,left,bits;uint8_t shifter,level; } dmc;
static int pal = 0,muted = 0;
static bool isFive;
static int step,stepLeft;                                                           // The sequencer's
static uint16_t pulseTable[30 * 16 + 1],otherTable[(3 * 15 + 2 * 15 + 127) * 16 + 1];
static uint32_t part[APU_MOST_CYCLES + 1];                                          // 16 / n, times 65536

static const uint8_t duties[4] = { 0x02,0x06,0x1E,0xF9 };                           // Bit 0 is step 0
static const int stepLengths[2][5] = { { 7457,7456,7458,7458,7452 },{ 8313,8314,8312,8314,8312 } };
static const uint16_t noisePeriods[2][16] = {
    { 4,8,16,32,64,96,128,160,202,254,380,508,762,1016,2034,4068 },
    { 4,8,14,30,60,88,118,148,188,236,354,472,708,944,1890,3778 }
};
static const uint16_t bitPeriods[2][16] = {
    { 428,380,340,320,286,254,226,214,190,160,142,128,106,84,72,54 },
    { 398,354,316,298,276,236,210,198,176,148,132,118,98,78,66,50 }
};

// *******************************************************************************************
//
//                                  The sequencer, and what it does
//
// *******************************************************************************************

static void KEEPINRAM(_Envelope)(ENVELOPE *e) {
    if (e->isStarting) { e->isStarting = false;e->level = 15;e->left = e->period; }
    else if (e->left > 0) e->left--;
    else {
        e->left = e->period;
        if (e->level > 0) e->level--; else if (e->loops) e->level = 15;
    }
}
static inline int _Level(const ENVELOPE *e) { return e->isConstant ? e->period : e->level; }

static int KEEPINRAM(_SweepTo)(const PULSE *p) {
    const int change = p->period >> (p->sweep & 7);
    return (p->sweep & 0x08) ? p->period - change - p->complement : p->period + change;
}
static void KEEPINRAM(_SeePulse)(PULSE *p) { p->isHeard = p->length > 0 && p->period >= 8 && _SweepTo(p) < 0x800; }

static void KEEPINRAM(_Quarter)(void) {
    for (int i = 0;i < 2;i++) _Envelope(&pulses[i].envelope);
    _Envelope(&noise.envelope);
    if (triangle.isReloading) triangle.linear = triangle.control & 0x7F; else if (triangle.linear > 0) triangle.linear--;
    if (!(triangle.control & 0x80)) triangle.isReloading = false;
}

static void KEEPINRAM(_Half)(void) {
    for (int i = 0;i < 2;i++) {
        PULSE *p = &pulses[i];
        if (p->length > 0 && !p->isHalted) p->length--;
        if (p->sweepLeft == 0 && (p->sweep & 0x80) && (p->sweep & 7) != 0 && p->period >= 8 && _SweepTo(p) < 0x800) p->period = (_SweepTo(p) < 0) ? 0 : _SweepTo(p);
        if (p->sweepLeft == 0 || p->isSweepStarting) { p->sweepLeft = (p->sweep >> 4) & 7;p->isSweepStarting = false; } else p->sweepLeft--;
        _SeePulse(p);
    }
    if (triangle.length > 0 && !(triangle.control & 0x80)) triangle.length--;
    if (noise.length > 0 && !noise.isHalted) noise.length--;
}

static void KEEPINRAM(_Sequence)(void) {
    if (!isFive || step != 3) _Quarter();
    if (step == 1 || step == (isFive ? 4 : 3)) _Half();
    if (step == (isFive ? 4 : 3)) { step = 0;stepLeft = stepLengths[pal][0] + 1; }
    else stepLeft = stepLengths[pal][++step];
}

int KEEPINRAM(APUNext)(void) { return (stepLeft < APU_MOST_CYCLES) ? stepLeft : APU_MOST_CYCLES; }

// *******************************************************************************************
//
//                                          The channels
//
// *******************************************************************************************

//
//      Each gives its level times the cycles that it had it.
//
static inline int _Pulse(PULSE *p,int cycles) {
    const int level = p->isHeard ? _Level(&p->envelope) : 0,period = (p->period + 1) * 2;
    if (level == 0) {                                                               // Only its phase goes on.
        p->left -= cycles;
        while (p->left <= 0) { p->left += period;p->step = (p->step - 1) & 7; }
        return 0;
    }
    int sum = 0;
    while (cycles >= p->left) {
        if ((duties[p->duty] >> p->step) & 1) sum += p->left;
        cycles -= p->left;
        p->left = period;p->step = (p->step - 1) & 7;
    }
    if ((duties[p->duty] >> p->step) & 1) sum += cycles;
    p->left -= cycles;
    return sum * level;
}

static inline int _TriangleLevel(void) { return (triangle.step < 16) ? 15 - triangle.step : triangle.step - 16; }

static inline int _Triangle(int cycles) {
    if (triangle.length == 0 || triangle.linear == 0) return _TriangleLevel() * cycles; // It stays where it was.
    int sum = 0;
    while (cycles >= triangle.left) {
        sum += _TriangleLevel() * triangle.left;
        cycles -= triangle.left;
        triangle.left = triangle.period + 1;triangle.step = (triangle.step + 1) & 31;
    }
    triangle.left -= cycles;
    return sum + _TriangleLevel() * cycles;
}

static inline int _Noise(int cycles) {
    const int level = (noise.length > 0) ? _Level(&noise.envelope) : 0;
    int sum = 0;
    while (cycles >= noise.left) {
        if (!(noise.shifter & 1)) sum += noise.left;
        cycles -= noise.left;
        noise.left = noise.period;
        const uint32_t bit = (noise.shifter ^ (noise.shifter >> (noise.isShort ? 6 : 1))) & 1;
        noise.shifter = (noise.shifter >> 1) | (bit << 14);
    }
    if (!(noise.shifter & 1)) sum += cycles;
    noise.left -= cycles;
    return sum * level;
}

static inline int _DMC(int cycles) {
    int sum = 0;
    while (dmc.bits > 0 && cycles >= dmc.left) {
        sum += dmc.level * dmc.left;
        cycles -= dmc.left;
        if (dmc.shifter & 1) { if (dmc.level <= 125) dmc.level += 2; } else if (dmc.level >= 2) dmc.level -= 2;
        dmc.shifter >>= 1;dmc.bits--;
        dmc.left = dmc.period;
    }
    if (dmc.bits > 0) dmc.left -= cycles;
    return sum + dmc.level * cycles;
}

int KEEPINRAM(APUMix)(int cycles) {
    int first = _Pulse(&pulses[0],cycles),second = _Pulse(&pulses[1],cycles),three = _Triangle(cycles),four = _Noise(cycles),five = _DMC(cycles);
    if (muted != 0) {
        if (muted & 1) first = 0;
        if (muted & 2) second = 0;
        if (muted & 4) three = 0;
        if (muted & 8) four = 0;
        if (muted & 16) five = 0;
    }
    stepLeft -= cycles;
    if (stepLeft <= 0) _Sequence();
    return pulseTable[((first + second) * part[cycles]) >> 16] + otherTable[((3 * three + 2 * four + five) * part[cycles]) >> 16];
}

void APUSetMuted(int channels) { muted = channels; }

// *******************************************************************************************
//
//                                           Registers
//
// *******************************************************************************************

static void _SetEnvelope(ENVELOPE *e,uint8_t data) { e->loops = (data & 0x20) != 0;e->isConstant = (data & 0x10) != 0;e->period = data & 15; }

void KEEPINRAM(APUWrite)(int reg,uint8_t data) {
    PULSE *p = &pulses[(reg >> 2) & 1];
    switch (reg) {
        case 0x00: case 0x04: _SetEnvelope(&p->envelope,data);p->isHalted = (data & 0x20) != 0;p->duty = data >> 6;break;
        case 0x01: case 0x05: p->sweep = data;p->isSweepStarting = true;_SeePulse(p);break;
        case 0x02: case 0x06: p->period = (p->period & 0x700) | data;_SeePulse(p);break;
        case 0x03: case 0x07:
            p->period = (p->period & 0xFF) | ((data & 7) << 8);
            if (p->isEnabled) p->length = apuLengths[data >> 3];
            p->step = 0;p->envelope.isStarting = true;_SeePulse(p);
            break;
        case 0x08: triangle.control = data;break;
        case 0x0A: triangle.period = (triangle.period & 0x700) | data;break;
        case 0x0B:
            triangle.period = (triangle.period & 0xFF) | ((data & 7) << 8);
            if (triangle.isEnabled) triangle.length = apuLengths[data >> 3];
            triangle.isReloading = true;
            break;
        case 0x0C: _SetEnvelope(&noise.envelope,data);noise.isHalted = (data & 0x20) != 0;break;
        case 0x0E: noise.period = noisePeriods[pal][data & 15];noise.isShort = (data & 0x80) != 0;break;
        case 0x0F: if (noise.isEnabled) noise.length = apuLengths[data >> 3];noise.envelope.isStarting = true;break;
        case 0x10: dmc.period = bitPeriods[pal][data & 15];break;
        case 0x11: dmc.level = data & 0x7F;break;
        case 0x15:
            for (int i = 0;i < 2;i++) { pulses[i].isEnabled = (data & (1 << i)) != 0;if (!pulses[i].isEnabled) pulses[i].length = 0;_SeePulse(&pulses[i]); }
            triangle.isEnabled = (data & 4) != 0;if (!triangle.isEnabled) triangle.length = 0;
            noise.isEnabled = (data & 8) != 0;if (!noise.isEnabled) noise.length = 0;
            break;
        case 0x17:
            isFive = (data & 0x80) != 0;
            step = 0;stepLeft = stepLengths[pal][0] + 3;
            if (isFive) { _Quarter();_Half(); }
            break;
        case APU_SAMPLE: dmc.shifter = data;dmc.bits = 8;dmc.left = dmc.period;break;
    }
}

void APUReset(bool isPower,bool isPAL) {
    pal = isPAL ? 1 : 0;
    if (isPower) {
        memset(pulses,0,sizeof(pulses));memset(&triangle,0,sizeof(triangle));memset(&noise,0,sizeof(noise));memset(&dmc,0,sizeof(dmc));
        for (int i = 1;i <= 480;i++) pulseTable[i] = 95.88 / (8128.0 / (i / 16.0) + 100) * 32767;
        for (int i = 1;i < (int)(sizeof(otherTable) / sizeof(otherTable[0]));i++) otherTable[i] = 163.67 / (24329.0 / (i / 16.0) + 100) * 32767;
        for (int i = 1;i <= APU_MOST_CYCLES;i++) part[i] = 16 * 65536 / i;
        noise.shifter = 1;noise.period = noise.left = noisePeriods[pal][0];
        pulses[0].complement = 1;isFive = false;
        for (int i = 0;i < 2;i++) pulses[i].left = 2;
        triangle.left = 1;
    }
    APUWrite(0x15,0);
    dmc.period = bitPeriods[pal][0];dmc.bits = 0;
    step = 0;stepLeft = stepLengths[pal][0];
}
