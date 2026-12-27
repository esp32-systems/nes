// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      apu_timing.c
//      Purpose :   The 2A03's sound, as the processor sees it
//      Date :      27th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Nothing is counted. The sequencer's next step has a time, and those that have passed are done when something is read or
//      written. Interrupts and DMA are told to the machine beforehand, with their times.
//
//      The sequencer has 4 steps or 5. On the 4 step one, the interrupt's flag is set in three cycles running, so reading it in the first
//      or second of them doesn't clear it for long.
//
//      The sample player is a byte that is being played, and a byte that waits. When the first is finished the other takes its place, and
//      DMA for another starts.
//

#include <string.h>
#include "common_module.h"
#include "apu2a03_module.h"

const uint8_t apuLengths[32] = {
    10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};

#define PASSED(now,at)  ((int32_t)((uint32_t)(now) - (uint32_t)(at)) >= 0)

static const int steps[2][5] = { { 7457,14913,22371,29829,37281 },{ 8313,16627,24939,33253,41565 } };
static const uint16_t rates[2][16] = {                                              // A bit of a sample, in cycles
    { 428,380,340,320,286,254,226,214,190,160,142,128,106,84,72,54 },
    { 398,354,316,298,276,236,210,198,176,148,132,118,98,78,66,50 }
};

static int pal = 0;
static uint8_t lengths[4];
static bool halted[4],isEnabled[4];
static uint32_t started;                                                            // The sequence's beginning
static int step;                                                                    // The next
static bool isFive,isInhibited;
static uint8_t lastControl;                                                         // $4017
static bool isFrameIRQ;                                                             // It is on, from frameIRQAt
static uint32_t frameIRQAt,frameIRQEnd;                                            // The sequencer sets it in 3 cycles, one after another
static bool isSampleIRQ;
static uint32_t sampleIRQAt;
static APUSAMPLE sample;
static uint32_t bitAt;                                                              // The end of the bit being played,
static int bits;                                                                    // and how many more there are in the byte, with it
static uint32_t dmaAt;
static bool isDMA;

static inline int _Period(void) { return rates[pal][sample.control & 15]; }
static inline uint32_t _ByteEnd(void) { return bitAt + (bits - 1) * _Period(); }
const APUSAMPLE *APTSample(void) { return &sample; }
uint16_t APTSampleAddress(void) { return sample.address; }

static void KEEPINRAM(_TellIRQ)(void) {
    if (isFrameIRQ && isSampleIRQ) APTSetIRQ(PASSED(frameIRQAt,sampleIRQAt) ? sampleIRQAt : frameIRQAt,true);
    else if (isFrameIRQ) APTSetIRQ(frameIRQAt,true);
    else APTSetIRQ(sampleIRQAt,isSampleIRQ);
}

static void KEEPINRAM(_PlanFrameIRQ)(uint32_t now) {                                // Its flag is off now. The next time it will be on
    isFrameIRQ = !isFive && !isInhibited;
    const uint32_t first = started + steps[pal][3] - 1;
    if ((int32_t)(frameIRQEnd - now) > 0) frameIRQAt = now + 1;                     // It has just been read, and is set again
    else frameIRQAt = PASSED(now,first) ? now + 1 : first;
    _TellIRQ();
}

static void KEEPINRAM(_Half)(void) { for (int i = 0;i < 4;i++) if (lengths[i] != 0 && !halted[i]) lengths[i]--; }

/**
 * @brief      The sequencer's steps, up to and including a time.
 */
static void KEEPINRAM(_Sequence)(uint32_t now) {
    while (true) {
        const uint32_t at = started + steps[pal][step];
        if (!PASSED(now,at)) return;
        if (step == 1 || step == (isFive ? 4 : 3)) _Half();
        if (step == (isFive ? 4 : 3)) { if (!isFive) frameIRQEnd = at + 1;step = 0;started = at + 1; }
        else step += (isFive && step == 2) ? 2 : 1;
    }
}

// *******************************************************************************************
//
//                                      The sample player
//
// *******************************************************************************************

static void KEEPINRAM(_PlanDMA)(uint32_t at) { dmaAt = at;isDMA = true;APTSetDMA(at,true); }

/**
 * @brief      The bytes that have finished by a time.
 */
static void KEEPINRAM(_Play)(uint32_t now) {
    while (true) {
        const uint32_t end = _ByteEnd();
        if (!PASSED(now,end)) return;
        bitAt = end + _Period();bits = 8;
        if (!sample.isFull) continue;
        sample.isFull = false;
        APTSend(APU_SAMPLE,sample.buffer,end);
        if (sample.left > 0 && !isDMA) _PlanDMA(end + 1);
    }
}

/**
 * @brief      Tell the machine about the next DMA before it is time for it.
 */
static void KEEPINRAM(_PlanNext)(void) { if (sample.isFull && sample.left > 0 && !isDMA) APTSetDMA(_ByteEnd() + 1,true); }

static void _StartSample(void) {
    sample.address = 0xC000 + sample.start * 64;
    sample.left = sample.length * 16 + 1;
}

void KEEPINRAM(APTSampleRead)(uint8_t data,uint32_t now) {
    _Play(now);
    isDMA = false;
    sample.buffer = data;sample.isFull = true;
    sample.address = (sample.address == 0xFFFF) ? 0x8000 : sample.address + 1;
    if (sample.left > 0 && --sample.left == 0) {
        if (sample.control & 0x40) _StartSample();
        else if (sample.control & 0x80) { isSampleIRQ = true;sampleIRQAt = now;_TellIRQ(); }
    }
    APTSetDMA(0,false);
    _PlanNext();
}

// *******************************************************************************************
//
//                                           Registers
//
// *******************************************************************************************

void KEEPINRAM(APTRun)(uint32_t now) { _Sequence(now);_Play(now); }

uint8_t KEEPINRAM(APTPeek)(uint32_t now) {
    _Sequence(now);
    uint8_t data = 0;
    for (int i = 0;i < 4;i++) if (lengths[i] != 0) data |= 1 << i;
    if (sample.left > 0) data |= 0x10;
    if (isFrameIRQ && PASSED(now,frameIRQAt)) data |= 0x40;
    if (isSampleIRQ && PASSED(now,sampleIRQAt)) data |= 0x80;
    return data;
}

uint8_t KEEPINRAM(APTRead)(uint32_t now) {
    const uint8_t data = APTPeek(now);
    if (data & 0x40) _PlanFrameIRQ(now);
    return data;
}

static void KEEPINRAM(_Load)(int n,uint8_t data,uint32_t now) {
    if (!isEnabled[n]) return;
    _Sequence(now);
    const uint8_t was = lengths[n];
    const int half = isFive ? 4 : 3;
    const bool isClocked = started + steps[pal][step] == now + 1 && (step == 1 || step == half);
    if (isClocked && was != 0) return;                                              // As it is counted : the new one is lost.
    _Sequence(now + 1);
    lengths[n] = apuLengths[data >> 3];
}

void KEEPINRAM(APTWrite)(int reg,uint8_t data,uint32_t now) {
    APTRun(now - 1);
    switch (reg) {                                                                  // (A clock in the next cycle doesn't see the first of these.)
        case 0x00: case 0x04: case 0x0C: _Sequence(now + 1);halted[reg >> 2] = (data & 0x20) != 0;break;
        case 0x08: _Sequence(now + 1);halted[2] = (data & 0x80) != 0;break;
        case 0x03: case 0x07: case 0x0B: case 0x0F: _Load(reg >> 2,data,now);break;
        case 0x10:
            _Play(now);
            while (PASSED(now,bitAt)) { bitAt += _Period();bits--; }                // (Never the last : _Play() has done that.)
            sample.control = data;
            if (!(data & 0x80)) { isSampleIRQ = false;_TellIRQ(); }
            _PlanNext();
            break;
        case 0x12: sample.start = data;break;
        case 0x13: sample.length = data;break;
        case 0x15:
            _Sequence(now);
            for (int i = 0;i < 4;i++) { isEnabled[i] = (data & (1 << i)) != 0;if (!isEnabled[i]) lengths[i] = 0; }
            isSampleIRQ = false;_TellIRQ();
            _Play(now);
            if (!(data & 0x10)) { sample.left = 0;isDMA = false;APTSetDMA(0,false); }
            else if (sample.left == 0) {
                _StartSample();
                if (!sample.isFull) _PlanDMA((now & 1) ? now + 3 : now + 4); else _PlanNext();
            }
            break;
        case 0x17:
            _Sequence(now);
            lastControl = data;
            isFive = (data & 0x80) != 0;isInhibited = (data & 0x40) != 0;
            started = now + ((now & 1) ? 3 : 4);step = 0;
            if (isFive) { started--;_Half();started++; }                            // Both of the clocks, at once
            if (isInhibited) isFrameIRQ = false;
            if (!isFrameIRQ) _PlanFrameIRQ(now);                                    // (If it was on it stays so.)
            else if (!PASSED(now,frameIRQAt)) _PlanFrameIRQ(now);
            break;
    }
    APTSend(reg,data,now);
}

void APTReset(bool isPower,bool isPAL,uint32_t now) {
    pal = isPAL ? 1 : 0;
    memset(lengths,0,sizeof(lengths));memset(isEnabled,0,sizeof(isEnabled));
    if (isPower) { memset(halted,0,sizeof(halted));memset(&sample,0,sizeof(sample));lastControl = 0; }
    sample.left = 0;sample.isFull = false;isDMA = false;
    isFrameIRQ = isSampleIRQ = false;sampleIRQAt = now;
    bits = 8;bitAt = (now & ~1) + _Period();
    frameIRQEnd = now;
    isFive = (lastControl & 0x80) != 0;isInhibited = (lastControl & 0x40) != 0;
    started = now - 2;step = 0;                                                     // As if $4017 had been written a little before
    APTSetDMA(0,false);
    _PlanFrameIRQ(now);
}
