// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      mouse.c
//      Purpose :   Mouse handler
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "runtime.h"
#include "hid_module.h"

static bool hasMousePacket = false;
static int lastX,lastY;

/**
 * @brief      Convert SDL mouse to packet information.
 *
 * @param[in]  wheel  Wheel movement, +ve away from the user, as in the USB report.
 */
void SYSUpdateMouse(int wheel) {
    static uint8_t packet[9];                                                       // The mouse packet.
    static USBREPORT report;                                                        // The report.
    float fx,fy;

    SDL_MouseButtonFlags buttons = SDL_GetMouseState(&fx,&fy);                      // Converted to absolute position
    int x = (int)fx,y = (int)fy;                                                    // SDL3 gives the position as floats.
    if (!hasMousePacket) {                                                          // First time, no movement : start from here.
        lastX = x;lastY = y;hasMousePacket = true;
    }
    HIDSetPointer(x,y);
    int dx = x - lastX;                                                             // Convert back to an offset.
    int dy = y - lastY;
    for (int i = 0;i < 9;i++) packet[i] = 0;                                        // Erase the packet data.
    packet[0] = dx & 0xFF;packet[1] = (dx >> 8) & 0xFF;                             // Convert offset to packet data
    packet[2] = dy & 0xFF;packet[3] = (dy >> 8) & 0xFF;  
    packet[4] = wheel & 0xFF;packet[5] = (wheel >> 8) & 0xFF;                       // Wheel movement
    packet[6] = (buttons & SDL_BUTTON_LMASK) ? 0xFF:0x00;                           // LMB
    packet[7] = (buttons & SDL_BUTTON_MMASK) ? 0xFF:0x00;                           // MMB
    packet[8] = (buttons & SDL_BUTTON_RMASK) ? 0xFF:0x00;                           // RMB

    report.type = 'M';                                                              // Build the USB report.
    report.vid = report.pid = 0;report.device = report.instance = 0;
    report.data = packet;report.length = 9;

    USBDispatchPacket(&report);
    lastX = x;lastY = y;                                                            // Save mouse absolute position.
}
