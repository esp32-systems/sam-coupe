// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sample.c
//      Purpose :   Sample playback : 16 bit mono samples added to the sound output, on top of
//                  the sound source (and any beep), on the board and in the runtime.
//      Date :      10th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The samples can be at any rate : they are stepped through at their rate against the
//      output's, interpolating between them. The output (the sound task, or SDL's audio
//      thread) calls _SNDSampleMix() for each of its samples.
//
// *******************************************************************************************
// *******************************************************************************************

#include "sound_module.h"
#include "sound_module_local.h"

static const int16_t *volatile sampleData = NULL;                                   // Playing, or NULL.
static uint32_t sampleCount;
static uint32_t sampleStep;                                                         // Per output sample, 16.16.
static uint64_t samplePosition;                                                     // 48.16

/**
 * @brief      Play samples, in place of any still playing. They must stay where they are
 *             until they have played.
 *
 * @param[in]  data   The samples, 16 bit signed, mono.
 * @param[in]  count  How many.
 * @param[in]  rate   Their rate, samples a second.
 */
void SNDPlaySample(const int16_t *data,uint32_t count,uint32_t rate) {
    sampleData = NULL;                                                              // Stopped while it is changed.
    if (data == NULL || count < 2) return;
    sampleCount = count;
    sampleStep = (uint32_t)(((uint64_t)rate << 16) / (uint32_t)SNDGetSampleFrequency());
    samplePosition = 0;
    sampleData = data;
}

/**
 * @return     true while samples are playing.
 */
bool SNDIsSamplePlaying(void) {
    return sampleData != NULL;
}

/**
 * @brief      Add the samples playing, if any, to an output sample.
 *
 * @param      left   The left sample
 * @param      right  The right sample
 */
void KEEPINRAM(_SNDSampleMix)(int16_t *left,int16_t *right) {
    const int16_t *data = sampleData;
    if (data == NULL) return;
    uint32_t index = (uint32_t)(samplePosition >> 16);
    if (index + 1 >= sampleCount) {                                                 // Finished.
        sampleData = NULL;
        return;
    }
    int32_t fraction = (int32_t)(samplePosition & 0xFFFF);
    int32_t level = data[index] + (((data[index+1] - data[index]) * fraction) >> 16);
    samplePosition += sampleStep;
    int32_t l = *left + level,r = *right + level;
    *left = (int16_t)(l > 32767 ? 32767 : (l < -32768 ? -32768 : l));
    *right = (int16_t)(r > 32767 ? 32767 : (r < -32768 ? -32768 : r));
}
