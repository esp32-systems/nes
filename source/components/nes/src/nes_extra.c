// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nes_extra.c
//      Purpose :   The sound that some cartridges have
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each makes the average of its level over some cycles, to be added to the 2A03's. Their loudness beside it isn't exact : it
//      depends on the resistors in the cartridge, and in the Famicom.
//

#include <math.h>
#include <string.h>
#include "common_module.h"
#include "ym2413_module.h"
#include "nes_extra.h"

#define PULSE_LEVEL     (4876)                                                      // One of the 2A03's pulses, as loud as it can be

static int chip = EXT_NONE;
static int32_t held = 0;                                                            // The last level of those that change seldom
static int left = 0;                                                                // Cycles until it is worked out again

// *******************************************************************************************
//
//                                               VRC6
//
// *******************************************************************************************

static struct { uint8_t control,low,high,step;int timer; } wave[3];                 // Two pulses, and a sawtooth
static uint8_t speed,saw;

static int KEEPINRAM(_Voice6)(int n) {
    if (!(wave[n].high & 0x80)) return 0;
    if (n == 2) return saw >> 3;
    return ((wave[n].control & 0x80) || wave[n].step <= ((wave[n].control >> 4) & 7)) ? wave[n].control & 15 : 0;
}

static int KEEPINRAM(_MixVRC6)(int cycles) {
    int area = 0;
    for (int n = 0;n < 3;n++) {
        int go = cycles;
        int period = (wave[n].low | ((wave[n].high & 15) << 8));
        period = ((speed & 4) ? period >> 8 : (speed & 2) ? period >> 4 : period) + 1;
        if ((speed & 1) || !(wave[n].high & 0x80)) { area += _Voice6(n) * go;continue; }
        while (go > 0) {
            const int take = (wave[n].timer < go) ? wave[n].timer : go;
            area += _Voice6(n) * take;
            go -= take;wave[n].timer -= take;
            if (wave[n].timer > 0) continue;
            wave[n].timer = period;
            if (n < 2) wave[n].step = (wave[n].step - 1) & 15;
            else {
                if (++wave[n].step == 14) wave[n].step = saw = 0;
                else if (!(wave[n].step & 1)) saw += wave[n].control & 0x3F;
            }
        }
    }
    return area * (PULSE_LEVEL / 15) / cycles;
}

static void _WriteVRC6(int reg,uint8_t data) {
    const int n = reg >> 2;
    if (reg == 3) { speed = data;return; }
    if (n > 2) return;
    if ((reg & 3) == 0) wave[n].control = data;
    if ((reg & 3) == 1) wave[n].low = data;
    if ((reg & 3) == 2) { wave[n].high = data;if (!(data & 0x80)) { wave[n].step = (n == 2) ? 0 : 15;if (n == 2) saw = 0; } }
}

// *******************************************************************************************
//
//                                               VRC7
//
// *******************************************************************************************

//
//      It is a YM2413 with 6 channels, no drums, and other instruments. It makes a sample every 36 cycles.
//
static int KEEPINRAM(_MixVRC7)(int cycles) {
    left -= cycles;
    if (left <= 0) {
        int32_t sample = 0;
        FMCRender(&sample,1);
        left += 36;held = sample * 3;
    }
    return held;
}
static void _WriteVRC7(int reg,uint8_t data) {
    if (reg < 8 || (reg >= 0x10 && reg < 0x16) || (reg >= 0x20 && reg < 0x26) || (reg >= 0x30 && reg < 0x36)) FMCWrite(reg,data);
}

// *******************************************************************************************
//
//                                               MMC5
//
// *******************************************************************************************

//
//      Two pulses like the 2A03's, without its sweep, and a DAC.
//
static struct { uint8_t control,length,volume,divider,step;bool isStarting;int period,timer; } pulse[2];
static uint8_t enabled,dac;
static int quarter;                                                                 // Cycles to the next, and how long it is
static int quarterLength = 7457;
static const uint8_t lengths[32] = { 10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30 };

static int KEEPINRAM(_MixMMC5)(int cycles) {
    static const uint8_t duties[4] = { 0x40,0x60,0x78,0x9F };
    quarter -= cycles;
    if (quarter <= 0) {
        quarter += quarterLength;
        for (int n = 0;n < 2;n++) {                                                 // Both of its counters go at 240Hz.
            if (pulse[n].length > 0 && !(pulse[n].control & 0x20)) pulse[n].length--;
            if (pulse[n].isStarting) { pulse[n].isStarting = false;pulse[n].volume = 15;pulse[n].divider = pulse[n].control & 15; }
            else if (pulse[n].divider > 0) pulse[n].divider--;
            else { pulse[n].divider = pulse[n].control & 15;if (pulse[n].volume > 0) pulse[n].volume--; else if (pulse[n].control & 0x20) pulse[n].volume = 15; }
        }
    }
    int area = 0;
    for (int n = 0;n < 2;n++) {
        if (pulse[n].length == 0) continue;
        const int volume = (pulse[n].control & 0x10) ? pulse[n].control & 15 : pulse[n].volume,duty = duties[pulse[n].control >> 6];
        for (int go = cycles;go > 0;) {
            const int take = (pulse[n].timer < go) ? pulse[n].timer : go;
            if (duty & (0x80 >> pulse[n].step)) area += volume * take;
            go -= take;pulse[n].timer -= take;
            if (pulse[n].timer <= 0) { pulse[n].timer = (pulse[n].period + 1) * 2;pulse[n].step = (pulse[n].step + 1) & 7; }
        }
    }
    return area * (PULSE_LEVEL / 15) / cycles + dac * 40;
}

static void _WriteMMC5(int reg,uint8_t data) {
    if (reg < 8) {
        const int n = reg >> 2;
        switch (reg & 3) {
            case 0: pulse[n].control = data;break;
            case 2: pulse[n].period = (pulse[n].period & 0x700) | data;break;
            case 3:
                pulse[n].period = (pulse[n].period & 0xFF) | ((data & 7) << 8);
                if (enabled & (1 << n)) pulse[n].length = lengths[data >> 3];
                pulse[n].isStarting = true;pulse[n].step = 0;
                break;
        }
    }
    if (reg == 0x11 && data != 0) dac = data;
    if (reg == 0x15) { enabled = data;for (int n = 0;n < 2;n++) if (!(data & (1 << n))) pulse[n].length = 0; }
}

// *******************************************************************************************
//
//                                             Namco 163
//
// *******************************************************************************************

//
//      It has up to 8 channels, each 15 cycles in turn, playing waves of 4 bit samples in its 128 bytes. Only one is heard at a time, so
//      with more they are quieter : here all are heard together, without the whistle that makes.
//
static uint8_t memory[128];
static int16_t outputs[8];
static int turn;
static bool isStopped;

static int KEEPINRAM(_MixNamco)(int cycles) {
    if (isStopped) return 0;
    left -= cycles;
    while (left <= 0) {
        left += 15;
        const int count = ((memory[0x7F] >> 4) & 7) + 1;
        turn = (turn + 1 < count) ? turn + 1 : 0;
        uint8_t *c = &memory[0x78 - turn * 8];
        const uint32_t length = (256 - (c[4] & 0xFC)) << 16,frequency = c[0] | (c[2] << 8) | ((c[4] & 3) << 16);
        uint32_t at = c[1] | (c[3] << 8) | (c[5] << 16);
        at += frequency;
        while (at >= length) at -= length;
        c[1] = at;c[3] = at >> 8;c[5] = at >> 16;
        const uint32_t sample = ((at >> 16) + c[6]) & 0xFF;
        const int nibble = (memory[sample >> 1] >> ((sample & 1) * 4)) & 15;
        held -= outputs[turn];
        outputs[turn] = (nibble - 8) * (c[7] & 15);
        held += outputs[turn];
        if (turn == count - 1) for (int i = count;i < 8;i++) { held -= outputs[i];outputs[i] = 0; }
    }
    return held * 87 / (((memory[0x7F] >> 4) & 7) + 1);
}

// *******************************************************************************************
//
//                                             Sunsoft 5B
//
// *******************************************************************************************

//
//      An AY-3-8910, but for its ports : three squares, noise and an envelope.
//
static uint8_t ay[16];
static struct { int timer;bool isHigh; } tones[3];
static int noiseTimer,envelopeTimer,envelopeStep;
static uint32_t noise;
static int32_t levels[32];

static int _Envelope(void) {                                                        // 0 to 31
    const int shape = ay[13] & 15,part = envelopeStep >> 5,at = envelopeStep & 31;
    const bool isUp = (shape & 4) != 0;
    if (part == 0) return isUp ? at : 31 - at;
    if (!(shape & 8)) return 0;
    if (shape & 1) return (isUp != ((shape & 2) != 0)) ? 31 : 0;                    // It stays there
    return ((isUp != ((shape & 2) && (part & 1)))) ? at : 31 - at;
}

static int32_t _LevelSunsoft(void) {
    int32_t level = 0;
    for (int n = 0;n < 3;n++) {
        const bool isOn = (tones[n].isHigh || (ay[7] & (1 << n))) && ((noise & 1) || (ay[7] & (8 << n)));
        if (isOn) level += (ay[8 + n] & 0x10) ? levels[_Envelope()] : (ay[8 + n] & 15) ? levels[(ay[8 + n] & 15) * 2 + 1] : 0;
    }
    return level;
}

static int KEEPINRAM(_MixSunsoft)(int cycles) {
    int32_t area = 0;
    for (int go = cycles;go > 0;) {
        const int take = (left < go) ? left : go;                                   // Everything is at multiples of 16
        area += held * take;
        go -= take;left -= take;
        if (left > 0) continue;
        left = 16;
        for (int n = 0;n < 3;n++) if (--tones[n].timer <= 0) {
            const int period = ay[n * 2] | ((ay[n * 2 + 1] & 15) << 8);
            tones[n].timer = (period == 0) ? 1 : period;tones[n].isHigh = !tones[n].isHigh;
        }
        if (--noiseTimer <= 0) { noiseTimer = ((ay[6] & 31) == 0 ? 1 : ay[6] & 31) * 2;noise = (noise >> 1) | (((noise ^ (noise >> 3)) & 1) << 16); }
        if (--envelopeTimer <= 0) {
            const int period = ay[11] | (ay[12] << 8);
            envelopeTimer = (period == 0) ? 1 : period;
            if (++envelopeStep >= 128) envelopeStep = 64;
        }
        held = _LevelSunsoft();
    }
    return area / cycles;
}

// *******************************************************************************************
//
//                                          Whichever it is
//
// *******************************************************************************************

int KEEPINRAM(EXTMix)(int cycles) {
    switch (chip) {
        case EXT_VRC6: return _MixVRC6(cycles);
        case EXT_VRC7: return _MixVRC7(cycles);
        case EXT_MMC5: return _MixMMC5(cycles);
        case EXT_NAMCO: return _MixNamco(cycles);
        case EXT_SUNSOFT: return _MixSunsoft(cycles);
    }
    return 0;
}

void EXTWrite(int address,uint8_t data) {
    const int reg = address & 0xFF;
    switch (address & 0xF00) {
        case AUD_VRC6: _WriteVRC6(reg,data);break;
        case AUD_VRC7: _WriteVRC7(reg,data);break;
        case AUD_MMC5: _WriteMMC5(reg,data);break;
        case AUD_NAMCO: if (reg < 0x80) memory[reg] = data; else isStopped = (data & 1) != 0;break;
        case AUD_SUNSOFT:
            ay[reg & 15] = data;
            if ((reg & 15) == 13) { envelopeStep = 0;envelopeTimer = ay[11] | (ay[12] << 8); }
            break;
    }
}

void EXTReset(int what,int clock) {
    chip = what;held = 0;left = 1;
    memset(wave,0,sizeof(wave));speed = saw = 0;
    for (int i = 0;i < 3;i++) { wave[i].timer = 1;tones[i].timer = 1;tones[i].isHigh = false; }
    memset(pulse,0,sizeof(pulse));pulse[0].timer = pulse[1].timer = 1;enabled = dac = 0;quarterLength = clock / 240;quarter = quarterLength;
    memset(memory,0,sizeof(memory));memset(outputs,0,sizeof(outputs));turn = 0;isStopped = false;
    memset(ay,0,sizeof(ay));ay[7] = 0xFF;noise = 1;noiseTimer = envelopeTimer = 1;envelopeStep = 64;
    for (int i = 0;i < 32;i++) levels[i] = (i < 2) ? 0 : PULSE_LEVEL * powf(10.0f,(i - 25) * 1.5f / 20.0f);
    if (what == EXT_VRC7) { FMCReset();FMCUseVRC7(true); }
}
