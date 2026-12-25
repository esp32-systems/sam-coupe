// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound_module.h
//      Purpose :   Sound : plays a sound source (the emulated sound chips), with a beep and
//                  samples over it, through the ES8311 codec to the 3.5mm jack (or SDL in
//                  the runtime).
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

//
//      A sound source fills a block of stereo samples : frames pairs of 16 bit signed
//      samples, left then right. It is called from the sound task (on the board, on core 1),
//      as the output needs them.
//
typedef void (*SNDSOURCEFUNCTION)(int16_t *stereo,int frames);

#ifndef RUNTIME
#define SOUND_MONO                                                                  // The board plays left and right mixed.
#endif

void SNDInitialise(void);                                                           // Start the sound output, silent.
#define SOUND_RECENT    (480)                                                       // Pairs of samples
void SNDGetRecent(int16_t *stereo);                                                 // The last played, for tests
void SNDSetSource(SNDSOURCEFUNCTION source);                                        // What is played (NULL : silence).
void SNDMute(bool mute);                                                            // Silence, the source not called (debugger)
APIX int SNDGetSampleFrequency(void);                                               // Samples a second of the output
APIX void SNDSetVolume(int volume);                                                 // Output volume, 0-100.
APIX void SNDBeep(int frequency,int ms);                                            // A square wave beep, over the source.
APIX void SNDPlaySample(const int16_t *data,uint32_t count,uint32_t rate);          // 16 bit mono samples, over the source.
APIX bool SNDIsSamplePlaying(void);
