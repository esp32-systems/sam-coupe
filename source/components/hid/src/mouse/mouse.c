// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      mouse.c
//      Purpose :   Handle USB Mouse Reports
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "hid_module.h"
#include "hid_module_local.h"

#define HID_MOUSE_XMAX      (1280)                                                  // Max extent of mouse is 1280x960
#define HID_MOUSE_YMAX      (960)

static int32_t xMouse = HID_MOUSE_XMAX / 2;                                         // Initially in screen centre.
static int32_t yMouse = HID_MOUSE_YMAX / 2;
static int32_t buttons = 0;
static int32_t movedX = 0,movedY = 0;                                               // Total movement
static bool isPresent = false;                                                      // It has sent something.
static int pointerX = -1,pointerY = -1;                                             // The PC's pointer
static int32_t wheel = 0;                                                           // Total wheel movement, +ve away from the user.

/**
 * @brief      Initialise the mouse subsystem
 */
void HIDMouseInitialise(void) {
    xMouse = HID_MOUSE_XMAX / 2;
    yMouse = HID_MOUSE_YMAX / 2;
    buttons = 0;
    wheel = 0;
}

/**
 * @brief      Handle mouse reports
 *
 * @param      r     USB Mouse report.
 */
void HIDProcessMouseReport(USBREPORT *r) {

    int16_t dx = (r->data[1] << 8) | (r->data[0]);                                  // Get dx dy from the HID report
    int16_t dy = (r->data[3] << 8) | (r->data[2]);
    int16_t dWheel = (r->data[5] << 8) | (r->data[4]);

    isPresent = true;movedX += dx;movedY += dy;
    int16_t x = xMouse+dx;                                                          // Update the position
    int16_t y = yMouse+dy;
    if (x < 0) x = 0;                                                               // Force into range
    if (x >= HID_MOUSE_XMAX) x = HID_MOUSE_XMAX-1;
    if (y < 0) y = 0;
    if (y >= HID_MOUSE_YMAX) y = HID_MOUSE_YMAX-1;

    xMouse = x;
    yMouse = y;
    wheel += dWheel;                                                                // Add wheel clicks to the total.

    buttons = 0;                                                                    // Convert the button records into a bit record.
    if (r->data[6]) buttons |= 0x01;
    if (r->data[7]) buttons |= 0x02;
    if (r->data[8]) buttons |= 0x04;
}

/**
 * @brief      Get the current mouse status. All of these pointers may be NULL
 *
 * @param      px        store x pos here
 * @param      py        store y pos here
 * @param      pButtons  store buttons here
 */
void HIDGetMouseStatus(int32_t *px,int32_t *py,int32_t *pButtons) {
    if (px != NULL) *px = xMouse;
    if (py != NULL) *py = yMouse;    
    if (pButtons != NULL) *pButtons = buttons;
}

/**
 * @brief      Get the mouse wheel position : the total of all wheel movement since
 *             initialisation, +1 for each click away from the user, -1 towards.
 *             Compare with an earlier value to see how far it has moved.
 *
 * @return     Wheel position.
 */
int32_t HIDGetMouseWheel(void) {
    return wheel;
}

/**
 * @brief      How far the mouse has moved, in its own units, ever.
 *
 * @return     false if there hasn't been one.
 */
bool HIDGetMouseMovement(int32_t *px,int32_t *py) {
    *px = movedX;*py = movedY;
    return isPresent;
}

/**
 * @brief      The PC's pointer has moved. (So what it points at can follow it exactly.)
 */
void HIDSetPointer(int x,int y) { pointerX = x;pointerY = y; }

bool HIDGetPointer(int *x,int *y) {
    *x = pointerX;*y = pointerY;
    return pointerX >= 0;
}
