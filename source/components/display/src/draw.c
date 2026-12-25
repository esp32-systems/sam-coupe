// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      draw.c
//      Purpose :   Drawing on the display's frame buffer, on the board and in the runtime.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "display_module.h"

/**
 * @brief      Write one pixel. It is not flushed.
 *
 * @param[in]  x     Horizontal, 0 to DSP_WIDTH-1
 * @param[in]  y     Vertical, 0 to DSP_HEIGHT-1
 * @param[in]  rgb   Colour, $RRGGBB
 */
void DSPSetPixel(int x,int y,uint32_t rgb) {
    if (x < 0 || y < 0 || x >= DSP_WIDTH || y >= DSP_HEIGHT) return;
    uint8_t *p = DSPGetFrameBuffer() + y * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL;
    p[0] = rgb & 0xFF;p[1] = (rgb >> 8) & 0xFF;p[2] = (rgb >> 16) & 0xFF;
}

/**
 * @brief      Fill a rectangle, clipped to the display. It is not flushed.
 *
 * @param[in]  x     Left
 * @param[in]  y     Top
 * @param[in]  w     Width
 * @param[in]  h     Height
 * @param[in]  rgb   Colour, $RRGGBB
 */
void DSPFillRect(int x,int y,int w,int h,uint32_t rgb) {
    if (x < 0) { w += x;x = 0; }
    if (y < 0) { h += y;y = 0; }
    if (x + w > DSP_WIDTH) w = DSP_WIDTH - x;
    if (y + h > DSP_HEIGHT) h = DSP_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    uint8_t *frameBuffer = DSPGetFrameBuffer();
    for (int i = 0;i < w;i++) DSPSetPixel(x + i,y,rgb);                             // One line,
    for (int j = 1;j < h;j++) {                                                     // copied down.
        memcpy(frameBuffer + (y + j) * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL,
               frameBuffer + y * DSP_STRIDE + x * DSP_BYTES_PER_PIXEL,w * DSP_BYTES_PER_PIXEL);
    }
}
