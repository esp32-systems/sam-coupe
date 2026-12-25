// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      keyboard.c
//      Purpose :   Keyboard event processor.
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "runtime.h"
#include "usb_keycodes.h"
/**
 * @brief      Convert an SDL event to a USB keyboard report : the modifiers and every key held.
 *
 * @param[in]  scanCode   The scan code (the same as the USB code)
 * @param[in]  modifiers  The modifiers
 * @param[in]  isDown     Indicates if key down
 */
void KBDProcessEvent(int scanCode,int modifiers,bool isDown) {

    static uint8_t packet[8];
    static uint8_t held[6];                                                         // Keys held, as a USB report (6 at most).

    if (scanCode > 0 && scanCode < 224) {                                           // Not a modifier : update the keys held.
        int slot = -1;
        for (int i = 0;i < 6;i++) {
            if (held[i] == scanCode) slot = i;
        }
        if (slot >= 0 && !isDown) held[slot] = 0;                                   // Released.
        if (slot < 0 && isDown) {                                                   // Pressed, in a free slot.
            for (int i = 0;i < 6 && slot < 0;i++) {
                if (held[i] == 0) { slot = i;held[i] = scanCode; }
            }
        }
    }
    //
    //      Convert the modifier to the USB format.
    //
    uint8_t usbModifier = 0;
    if (modifiers & SDL_KMOD_LCTRL) usbModifier |= KEY_MOD_LCTRL;
    if (modifiers & SDL_KMOD_RCTRL) usbModifier |= KEY_MOD_RCTRL;
    if (modifiers & SDL_KMOD_LSHIFT) usbModifier |= KEY_MOD_LSHIFT;
    if (modifiers & SDL_KMOD_RSHIFT) usbModifier |= KEY_MOD_RSHIFT;
    if (modifiers & SDL_KMOD_LALT) usbModifier |= KEY_MOD_LALT;
    if (modifiers & SDL_KMOD_RALT) usbModifier |= KEY_MOD_RALT;
    if (modifiers & SDL_KMOD_LGUI) usbModifier |= KEY_MOD_LMETA;                    // The Windows keys.
    if (modifiers & SDL_KMOD_RGUI) usbModifier |= KEY_MOD_RMETA;
    //
    //      Construct a fake USB packet & report
    //
    USBREPORT report;
    packet[0] = usbModifier;packet[1] = 0;
    for (int i = 0;i < 6;i++) packet[2+i] = held[i];

    report.type = 'K';
    report.vid = report.pid = 0;report.device = report.instance = 0;
    report.data = packet;report.length = 8;
    USBDispatchPacket(&report);
}
