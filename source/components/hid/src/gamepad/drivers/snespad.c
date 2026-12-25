// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      snespad.c
//      Purpose :   Driver for the Olimex badged SNES pad 081F:E401
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "hid_module.h"
#include "hid_module_local.h"

/**
 * @brief      Handle report for 081f:e401
 *
 * @param      r     USB report data
 * @param      gp    The pad
 */

void HIDGeneric_081f_e401(USBREPORT *r,HIDGAMEPAD *gp) {
    if (r->length < 6) return;
    gp->dx = gp->dy = 0;                                                            // Read DPAD
    if (r->data[0] != 0x7F) gp->dx = (r->data[0] == 0x00) ? -1 : 1;
    if (r->data[1] != 0x7F) gp->dy = (r->data[1] == 0x00) ? -1 : 1;
    gp->a = (r->data[5] & 0x20) != 0;                                               // Read buttons
    gp->b = (r->data[5] & 0x40) != 0;
    gp->x = (r->data[5] & 0x10) != 0;
    gp->y = (r->data[5] & 0x80) != 0;
    if (r->length < 7) return;
    gp->buttons = ((r->data[6] & 0x01) ? HIDPAD_LB : 0) | ((r->data[6] & 0x02) ? HIDPAD_RB : 0) |
                  ((r->data[6] & 0x10) ? HIDPAD_VIEW : 0) | ((r->data[6] & 0x20) ? HIDPAD_MENU : 0);
}

//
//      Byte 0 : DX 7F (centred) 00 (left) FF (right)
//      Byte 1 : DY 7F (centred) 00 (up)   FF (down)
//      Byte 5 : A (bit 5) B (bit 6) X (bit 4) Y (bit 7) all logic 1 when pressed.
//      Byte 6 : L (bit 0) R (bit 1) Select (bit 4) Start (bit 5)
//      