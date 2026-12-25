// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound_module_local.h
//      Purpose :   Sound internals
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

//
//      The ES8311 codec : set up over the board's I2C bus, its samples over I2S 0, with the
//      P4 the I2S master (MCLK 256 x the sample rate). It drives the jack directly : there
//      is no amplifier. GPIO6 (CODEC_PWR_DIS#) high powers it.
//
#define SOUND_SAMPLE_RATE   (48000)
#define SOUND_I2S_PORT      (0)
#define SOUND_MCLK_GPIO     (13)
#define SOUND_BCLK_GPIO     (12)
#define SOUND_WS_GPIO       (10)
#define SOUND_DOUT_GPIO     (9)                                                     // To the codec's DSDIN
#define SOUND_DIN_GPIO      (11)                                                    // From the codec's ASDOUT (not used)
#define SOUND_POWER_GPIO    (6)
#define SOUND_VOLUME        (70)                                                    // Initial volume, 0-100

#define SOUND_BLOCK         (256)                                                   // Frames made at a time (5.3ms)
#define SOUND_TASK_CORE     (1)
#define SOUND_TASK_PRIORITY (10)

void _SNDBeepMix(int16_t *left,int16_t *right);                                     // Add the beep to a sample (beep.c).
void _SNDSampleMix(int16_t *left,int16_t *right);                                   // Add the samples playing (sample.c).
