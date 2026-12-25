// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      usb_module.h
//      Purpose :   USB : the HID devices (keyboard, mouse, gamepads) on the board's USB hub,
//                  passed on as reports.
//      Date :      11th December 2026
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

typedef struct _usbReport {                                                         // USB Report record passed to handler
    uint8_t     type;                                                               // 'K' keyboard, 'M' mouse, 'G' other HID report,
                                                                                    // 'D' report descriptor (other HID, on mount),
                                                                                    // 'U' HID interface unmounted (no data)
    uint8_t     device,instance;                                                    // USB address and HID interface ('G' 'D' 'U')
    uint16_t    vid,pid;
    uint8_t     *data;
    uint16_t    length;
} USBREPORT;

typedef bool (*USBHANDLERFUNCTION)(USBREPORT *report);                              // Handler pointer type.

void USBInitialise(void);                                                           // USB prototypes
bool USBInstallHandler(USBHANDLERFUNCTION handler);
void USBPretend(USBREPORT *r);                                                      // As if a device had sent it, for tests
APIX void USBWaitForDevices(void);                                                  // Wait until the devices plugged in are set up.
APIX bool USBDevicesSettled(void);                                                  // True if there's no need to wait for them.
APIX uint32_t USBDeviceChanges(void);                                               // Count of devices mounted and unmounted.
