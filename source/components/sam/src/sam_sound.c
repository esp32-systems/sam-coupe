// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sam_sound.c
//      Purpose :   The SAA1099, and the beeper
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      What the Z80 writes is queued with its time. Core 1 makes the samples, a little behind. (The queue is from coco-dragon's
//      coco_sound.c.)
//
//      The SAA1099, at 8MHz :
//
//          00-05   How loud each channel is : left, bits 0-3, and right, bits 4-7
//          08-0D   Each one's note, and 10-12 its octave, two in each : 15625 x 2^octave / (511 - note) Hz
//          14 15   Which have a tone, and noise
//          16      How fast the two noises are, for channels 0-2 and 3-5 : 31250, 15625 or 7812Hz, or as channel 0 or 3
//          18 19   The envelopes, for channels 2 and 5. They are clocked by channels 1 and 4, or by writing the register's number
//          1C      1 : on. 2 : stopped at the start
//

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "sam_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define EVENTS          (8192)                                                      // A power of 2
#define PLAY_BEHIND     (SAM_CLOCK / 1000 * 36)                                     // T-states. More than a frame and a block
#define PLAY_MOST       (SAM_CLOCK / 1000 * 120)                                    // Any more, and miss some out
#define CHANNELS        (6)
#define LEVEL           (180.0f)                                                    // For each of a channel's 15
#define BEEPER_LEVEL    (5000.0f)
#define ENVELOPE_ON     (0x80)
#define ENVELOPE_WRITE  (0x20)                                                      // Clocked by writing its number
#define ENVELOPE_COARSE (0x10)
#define CLOCKED         (0x40)                                                      // An event : the register has only been chosen

typedef struct { uint32_t time;uint8_t reg,data; } EVENT;

static EVENT *events;
static uint32_t in = 0,out = 0;
static uint32_t machineTime = 0;                                                    // How far the machine has got
static uint32_t playTime = 0,playPart = 0;                                          // How far the sound has, and 65536ths
static uint32_t perSample;                                                          // T-states, in 65536ths
static float tick;                                                                  // The chip's 31250Hz, in a sample

static struct { float left;bool isHigh; } tone[CHANNELS];                           // left : samples until it changes
static struct { float left;uint32_t bits; } noise[2];
static struct { int at;bool isDone; } envelope[2];                                  // 0-31 : where it has got to
static uint8_t reg[32];
static float beeper = 0.0f,steady[2];

#define GET(v)          __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)        __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

bool AUDInitialise(int sampleRate) {
    #ifdef RUNTIME
    events = malloc(sizeof(EVENT) * EVENTS);
    #else
    events = heap_caps_malloc(sizeof(EVENT) * EVENTS,MALLOC_CAP_SPIRAM);
    #endif
    perSample = (uint32_t)(65536.0 * SAM_CLOCK / sampleRate + 0.5);
    tick = 31250.0f / sampleRate;
    noise[0].bits = noise[1].bits = 0x3FFFF;
    return events != NULL;
}

void KEEPINRAM(AUDWrite)(int r,uint8_t data,int64_t now) {
    if (events == NULL || in - GET(out) >= EVENTS) return;                          // (Full : it is running flat out.)
    events[in % EVENTS] = (EVENT){ (uint32_t)now,r,data };
    SET(in,in + 1);
}

void KEEPINRAM(AUDAdvance)(int64_t now) { SET(machineTime,(uint32_t)now); }
void AUDReset(int64_t now) { for (int i = 0;i < 32;i++) AUDWrite(i,0,now);AUDWrite(SOUND_BEEPER,0,now); }

// *******************************************************************************************
//
//                                         The SAA1099
//
// *******************************************************************************************

/**
 * @return     How loud an envelope is now, 0-15. Its shapes : nothing, all, down, down again and again, up and down, that again and
 *             again, up, and up again and again.
 */
static int _Shape(int n) {
    const int shape = (reg[0x18 + n] >> 1) & 7,at = envelope[n].at;
    int v;
    switch(shape) {
        case 0:     v = 0;break;
        case 1:     v = 15;break;
        case 2:     v = envelope[n].isDone ? 0 : 15 - at;break;
        case 3:     v = 15 - (at & 15);break;
        case 4:     v = envelope[n].isDone ? 0 : (at < 16) ? at : 31 - at;break;
        case 5:     v = (at < 16) ? at : 31 - at;break;
        case 6:     v = envelope[n].isDone ? 0 : at;break;
        default:    v = at & 15;break;
    }
    return (reg[0x18 + n] & ENVELOPE_COARSE) ? v & 14 : v;
}

static void KEEPINRAM(_StepEnvelope)(int n) {
    const uint8_t r = reg[0x18 + n];
    const int length = ((r & 0x0C) == 0x08) ? 32 : 16;                              // Up and down
    if (!(r & ENVELOPE_ON) || envelope[n].isDone) return;
    envelope[n].at += (r & ENVELOPE_COARSE) ? 2 : 1;
    if (envelope[n].at < length) return;
    envelope[n].at = 0;
    envelope[n].isDone = (r & 2) == 0;                                              // (The odd ones go on.)
}

static void KEEPINRAM(_StepNoise)(int n) {
    const uint32_t b = noise[n].bits;
    noise[n].bits = (b << 1) | (((b >> 17) ^ (b >> 10)) & 1);
}

static void KEEPINRAM(_Do)(const EVENT *e) {
    if (e->reg == SOUND_BEEPER) { beeper = e->data ? BEEPER_LEVEL : 0.0f;return; }
    const int r = e->reg & 31;
    if (e->reg & CLOCKED) { if ((r == 0x18 || r == 0x19) && (reg[r] & ENVELOPE_WRITE)) _StepEnvelope(r - 0x18);return; }
    reg[r] = e->data;
    if (r == 0x18 || r == 0x19) { envelope[r - 0x18].at = 0;envelope[r - 0x18].isDone = false; }
    if (r == 0x1C && (e->data & 2)) {
        for (int i = 0;i < CHANNELS;i++) { tone[i].left = 0;tone[i].isHigh = false; }
    }
}

/**
 * @brief      Go on by a sample.
 *
 * @param      total  Left and right, to be added to
 */
static void KEEPINRAM(_Sample)(float *total) {
    if ((reg[0x1C] & 3) != 1) return;
    float noisy[2];
    int changes[CHANNELS];
    float high[CHANNELS];
    for (int c = 0;c < CHANNELS;c++) {
        const int octave = (reg[0x10 + c / 2] >> ((c & 1) * 4)) & 7;
        float now = 0.0f,sum = 0.0f;                                                // Part of the sample that it is high
        changes[c] = 0;
        while (tone[c].left < 1.0f) {
            if (tone[c].isHigh) sum += tone[c].left - now;
            now = tone[c].left;
            tone[c].isHigh = !tone[c].isHigh;
            tone[c].left += (511 - reg[8 + c]) / (tick * (1 << octave));            // (A new note is from the next change.)
            changes[c]++;
        }
        if (tone[c].isHigh) sum += 1.0f - now;
        tone[c].left -= 1.0f;
        high[c] = sum;
    }
    for (int n = 0;n < 2;n++) {
        const int speed = (reg[0x16] >> (n * 4)) & 3;
        if (speed == 3) for (int i = 0;i < changes[n * 3];i++) _StepNoise(n);
        else {
            noise[n].left -= tick / (1 << speed);
            while (noise[n].left < 0.0f) { noise[n].left += 1.0f;_StepNoise(n); }
        }
        noisy[n] = noise[n].bits & 1;
        if (!(reg[0x18 + n] & ENVELOPE_WRITE)) for (int i = 0;i < changes[n * 3 + 1];i++) _StepEnvelope(n);
    }
    for (int c = 0;c < CHANNELS;c++) {
        const bool hasTone = (reg[0x14] >> c) & 1,hasNoise = (reg[0x15] >> c) & 1;
        const float t = high[c],n = noisy[c / 3];
        float level = hasTone ? (hasNoise ? t * (1.0f - n * 0.5f) : t) : (hasNoise ? n : 0.0f);
        const int e = (c == 2) ? 0 : (c == 5) ? 1 : -1;
        int left = reg[c] & 15,right = reg[c] >> 4;
        if (e >= 0 && (reg[0x18 + e] & ENVELOPE_ON)) {
            const int shape = _Shape(e);
            level = 1.0f - level;                                                   // With neither, it is the envelope alone.
            left = (left & 14) * shape / 16;
            right = (right & 14) * ((reg[0x18 + e] & 1) ? 15 - shape : shape) / 16;
        }
        total[0] += level * left * LEVEL;total[1] += level * right * LEVEL;
    }
}

// *******************************************************************************************
//
//                                         The samples
//
// *******************************************************************************************

/**
 * @brief      Do what was written until a time.
 *
 * @return     The beeper, on average
 */
static float KEEPINRAM(_Run)(uint32_t until) {
    const uint32_t length = until - playTime;
    float sum = 0.0f;
    while (out != GET(in)) {
        const EVENT *e = &events[out % EVENTS];
        if ((int32_t)(e->time - until) > 0) break;
        if ((int32_t)(e->time - playTime) > 0) { sum += beeper * (e->time - playTime);playTime = e->time; }
        _Do(e);
        SET(out,out + 1);
    }
    sum += beeper * (until - playTime);
    playTime = until;
    return (length == 0) ? beeper : sum / length;
}

static int16_t KEEPINRAM(_Limit)(float y,int side) {
    steady[side] += (y - steady[side]) * 0.0005f;                                   // Nothing below about 4Hz
    const float x = y - steady[side];
    return (x > 32767.0f) ? 32767 : (x < -32768.0f) ? -32768 : (int16_t)x;
}

static void KEEPINRAM(_Make)(int16_t *stereo,int frames,uint32_t step,uint32_t now) {
    for (;frames > 0;frames--) {
        playPart += step;
        const uint32_t cycles = playPart >> 16;
        playPart &= 0xFFFF;
        const bool isRunning = (int32_t)(now - playTime) > (int32_t)cycles;         // (Stopped : the same goes on.)
        const float b = isRunning ? _Run(playTime + cycles) : beeper;
        float total[2] = { b,b };
        _Sample(total);
        *stereo++ = _Limit(total[0],0);*stereo++ = _Limit(total[1],1);
    }
}

void AUDFill(int16_t *stereo,int frames) {
    static float average = PLAY_BEHIND;
    const uint32_t now = GET(machineTime);
    int32_t behind = (int32_t)(now - playTime);
    if (behind > PLAY_MOST || behind < 0) {                                         // Faster than real, or restarted
        _Run(now - PLAY_BEHIND);
        behind = PLAY_BEHIND;average = PLAY_BEHIND;
    }
    average += ((float)behind - average) * 0.02f;
    float change = (average - PLAY_BEHIND) * (0.015f / (PLAY_BEHIND / 2));
    change = (change > 0.015f) ? 0.015f : (change < -0.015f) ? -0.015f : change;
    _Make(stereo,frames,(uint32_t)((float)perSample * (1.0f + change)),now);
}
