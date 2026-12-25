// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display_module.h
//      Purpose :   Display : the board's HDMI output, a 1280 x 720 60Hz RGB888 frame buffer.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

#define DSP_WIDTH           (1280)                                                  // Pixels across
#define DSP_HEIGHT          (720)                                                   // Lines down
#define DSP_BYTES_PER_PIXEL (3)                                                     // RGB888 : blue, green, red in memory.
#define DSP_STRIDE          (DSP_WIDTH * DSP_BYTES_PER_PIXEL)                       // Bytes from one line to the next.

void DSPSetRefresh(int hertz);                                                      // (Board) 50 or 60, before it is started
int DSPGetRefresh(void);
bool DSPGetSync(uint64_t *at,uint32_t *period);                                     // When its last frame began, and how long
                                                                                    // one is, in microseconds. false : not known
APIX void DSPInitialise(void);                                                      // Start the display, all black.
APIX uint8_t *DSPGetFrameBuffer(void);                                              // The frame buffer, which is shown.
APIX void DSPFlush(int y,int lines);                                                // Make lines written show (cache).
void DSPSetWait(void (*wait)(void));                                                // (Board) DSPGetFrameBuffer() calls it first.
APIX uint8_t *DSPRowBuffer(void);                                                   // A row to build (DSP_STRIDE bytes),
APIX void DSPRowOutput(uint8_t *row,int x,int width,int y,int rows);                // then out : bytes x.. of rows y..
APIX void DSPSetPixel(int x,int y,uint32_t rgb);                                    // Write one pixel, $RRGGBB (not flushed).
APIX void DSPFillRect(int x,int y,int w,int h,uint32_t rgb);                        // Fill a rectangle (not flushed).
