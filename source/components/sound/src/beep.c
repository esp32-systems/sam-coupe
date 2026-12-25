// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      beep.c
//      Purpose :   A beep : a square wave added to the sound output, on top of the sound source,
//                  on the board and in the runtime.
//      Date :      10th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It does not use the sound source, so it leaves what the program has set up there alone.
//      The output (the sound task, or SDL's audio thread) calls _SNDBeepMix() for each
//      sample.
//
// *******************************************************************************************
// *******************************************************************************************

#include "sound_module.h"
#include "sound_module_local.h"

#define BEEP_LEVEL  (6000)                                                          // Square wave, + or - this.

static volatile uint32_t beepSamples = 0;                                           // Samples left to play.
static volatile uint32_t beepStep = 0;                                              // Phase step (32 bits a cycle).
static uint32_t beepPhase = 0;

/**
 * @brief      Play a beep, in place of any still playing.
 *
 * @param[in]  frequency  Hz
 * @param[in]  ms         Length, in milliseconds
 */
void SNDBeep(int frequency,int ms) {
    uint32_t rate = (uint32_t)SNDGetSampleFrequency();
    beepSamples = 0;                                                                // Stopped while it is changed.
    beepStep = (uint32_t)(((uint64_t)frequency << 32) / rate);
    beepPhase = 0;
    beepSamples = (uint32_t)((uint64_t)rate * ms / 1000);
}

/**
 * @brief      Add the beep, if one is playing, to a sample.
 *
 * @param      left   The left sample
 * @param      right  The right sample
 */
void KEEPINRAM(_SNDBeepMix)(int16_t *left,int16_t *right) {
    if (beepSamples == 0) return;
    beepSamples--;
    beepPhase += beepStep;
    int level = (beepPhase & 0x80000000) ? BEEP_LEVEL : -BEEP_LEVEL;
    int l = *left + level,r = *right + level;
    *left = (int16_t)(l > 32767 ? 32767 : (l < -32768 ? -32768 : l));
    *right = (int16_t)(r > 32767 ? 32767 : (r < -32768 ? -32768 : r));
}
