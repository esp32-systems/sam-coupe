// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hid_module.h
//      Purpose :   Mouse and gamepad
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
 
#pragma once
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"
#include "usb_module.h"
#include "keyboard_module.h"

#define HID_MAX_GAMEPADS    (4)                                                     // Players 0-3.

//
//      A pad's buttons, named as on an Xbox pad : A is the bottom one.
//
enum {
    HIDPAD_A = 0x0001,HIDPAD_B = 0x0002,HIDPAD_X = 0x0004,HIDPAD_Y = 0x0008,        // Bottom, right, left, top
    HIDPAD_VIEW = 0x0010,HIDPAD_GUIDE = 0x0020,HIDPAD_MENU = 0x0040,                // (View is Select, Menu is Start.)
    HIDPAD_LS = 0x0080,HIDPAD_RS = 0x0100,HIDPAD_LB = 0x0200,HIDPAD_RB = 0x0400,    // The sticks pushed in, the shoulders
    HIDPAD_UP = 0x0800,HIDPAD_DOWN = 0x1000,HIDPAD_LEFT = 0x2000,HIDPAD_RIGHT = 0x4000,
    HIDPAD_SHARE = 0x8000
};

typedef struct _GamePad {
    bool        connected;                                                          // A gamepad (false : player 0's keyboard stand in)
    int16_t     dx,dy;                                                              // D-pad : -1, 0 or 1 (+1 right, down)
    bool        a,b,x,y;                                                            // Buttons, as on a SNES pad : A right, B bottom,
                                                                                    // X top, Y left.
    int8_t      lx,ly,rx,ry;                                                        // The sticks, -128 to 127 (right, down)
    uint8_t     lt,rt;                                                              // The triggers, 0 to 255
    uint16_t    buttons;                                                            // HIDPAD_ values : all the above, and the rest
} HIDGAMEPAD;

void HIDInitialise(void);
APIX void HIDGetMouseStatus(int32_t *px,int32_t *py,int32_t *pButtons);
APIX int32_t HIDGetMouseWheel(void);
bool HIDGetMouseMovement(int32_t *px,int32_t *py);                                  // Ever, false if there's no mouse yet
void HIDSetPointer(int x,int y);                                                    // The PC's, on the display
bool HIDGetPointer(int *x,int *y);                                                  // false on the board
APIX HIDGAMEPAD *HIDReadGamepad(uint32_t player);                                   // NULL if no pad (player 0 : the keyboard)
