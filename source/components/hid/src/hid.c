// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hid.c
//      Purpose :   Mouse and gamepad USB reports
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "hid_module.h"
#include "hid_module_local.h"

/**
 * @brief      Handle USB HID reports, send to the appropriate code.
 *
 * @param      r     USB HID report
 *
 * @return     False as we don't consume them.
 */
static bool _HIDReportHandler(USBREPORT *r) {
    switch(r->type) {
        case 'M':
            HIDProcessMouseReport(r);break;
        case 'G':                                                                   // Gamepads : reports, descriptors, unplugged.
        case 'D':
        case 'U':
            HIDProcessGenericReport(r);break;
    }
    return false;
}

/**
 * @brief      Start the mouse and gamepad, and the keyboard (the gamepad's stand in).
 */
void HIDInitialise(void) {
    static bool isInitialised = false;                                              // Only initialise once.
    if (isInitialised) return;
    isInitialised = true;
    HIDGamepadInitialise();                                                         // No gamepads yet.
    KBDInitialise();                                                                // Keyboard, USB and common.
    HIDMouseInitialise();                                                           // Initialise mouse.
    USBInstallHandler(_HIDReportHandler);                                           // Add a handler for USB HID reports.
}
