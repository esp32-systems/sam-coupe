// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      render.c
//      Purpose :   The display in the runtime : the frame buffer, shown in the window.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>

static uint8_t *frameBuffer = NULL;                                                 // As the board's : 3 bytes a pixel,
static SDL_Surface *frameSurface = NULL;                                            // blue, green, red.

/**
 * @brief      Start the display : the frame buffer, all black.
 */
void DSPSetRefresh(int hertz) { }                                                   // (The PC's own display is as it is.)
int DSPGetRefresh(void) { return 60; }
bool DSPGetSync(uint64_t *at,uint32_t *period) { return false; }

void DSPInitialise(void) {
    if (frameBuffer != NULL) return;
    frameBuffer = calloc(DSP_STRIDE * DSP_HEIGHT,1);
    frameSurface = SDL_CreateSurfaceFrom(DSP_WIDTH,DSP_HEIGHT,SDL_PIXELFORMAT_BGR24,frameBuffer,DSP_STRIDE);
}

/**
 * @return     The frame buffer : DSP_HEIGHT lines of DSP_STRIDE bytes, 3 bytes a pixel
 *             (blue, green, red).
 */
uint8_t *DSPGetFrameBuffer(void) {
    return frameBuffer;
}

/**
 * @brief      Make lines written show : the window is drawn from the frame buffer each
 *             frame, so there is nothing to do.
 *
 * @param[in]  y      First line
 * @param[in]  lines  Number of lines
 */
void DSPFlush(int y,int lines) {
}

/**
 * @return     A row to build, for DSPRowOutput() : here, always the same one.
 */
uint8_t *DSPRowBuffer(void) {
    static uint8_t row[DSP_STRIDE];
    return row;
}

/**
 * @brief      Copy a row built (from DSPRowBuffer()) to the frame buffer : here, at once.
 *
 * @param      row    The row
 * @param[in]  x      The first byte (of DSP_STRIDE) to copy
 * @param[in]  width  How many bytes
 * @param[in]  y      The first line it goes to
 * @param[in]  rows   How many lines (each the same)
 */
void DSPRowOutput(uint8_t *row,int x,int width,int y,int rows) {
    for (int r = 0;r < rows;r++) memcpy(frameBuffer + (y + r) * DSP_STRIDE + x,row + x,width);
}

/**
 * @brief      Show the frame buffer, scaled to fit the window.
 *
 * @param      surface  The window's surface ; NULL (headless) draws nothing.
 */
void RNDRender(SDL_Surface *surface) {
    if (surface == NULL || frameSurface == NULL) return;
    SDL_BlitSurfaceScaled(frameSurface,NULL,surface,NULL,SDL_SCALEMODE_LINEAR);
}
