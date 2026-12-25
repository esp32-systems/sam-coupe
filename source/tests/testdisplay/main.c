// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Display test : a white frame round the edge, colour bars (red, green,
//                  blue, white, yellow, cyan, magenta, grey), and a block that moves across
//                  the bottom, its speed logged.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "samcoupe.h"

static const uint32_t bars[] = { 0xFF0000,0x00FF00,0x0000FF,0xFFFFFF,0xFFFF00,0x00FFFF,0xFF00FF,0x808080 };

/**
 * @brief      Draw the test picture, then move the block for ever.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    LOG("Display started");
    DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0x000040);                                 // Dark blue background
    DSPFillRect(0,0,DSP_WIDTH,2,0xFFFFFF);                                          // Frame, 2 pixels
    DSPFillRect(0,DSP_HEIGHT-2,DSP_WIDTH,2,0xFFFFFF);
    DSPFillRect(0,0,2,DSP_HEIGHT,0xFFFFFF);
    DSPFillRect(DSP_WIDTH-2,0,2,DSP_HEIGHT,0xFFFFFF);
    for (int i = 0;i < 8;i++) {                                                     // Colour bars
        DSPFillRect(80 + i * 140,80,120,440,bars[i]);
    }
    DSPFlush(0,DSP_HEIGHT);

    int x = 0,frames = 0;
    uint32_t next = COMClock() + 1000;
    while (COMAppRunning()) {
        DSPFillRect(x,600,40,60,0x000040);                                          // Move the block
        x = (x + 4) % (DSP_WIDTH - 40);
        DSPFillRect(x,600,40,60,0xFFFF00);
        DSPFlush(600,60);
        frames++;
        if (COMClock() >= next) {
            LOG("%d updates a second",frames);
            frames = 0;next += 1000;
        }
        COMWait(16);
    }
    return 0;
}
