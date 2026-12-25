// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      usb_module_local.h
//      Purpose :   USB : library internals.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "tusb.h"

#define USBHANDLERCOUNT     (4)                                                     // Max # report handlers supported
#define USB_SETTLE_MIN      (2000)                                                  // USBWaitForDevices() : at least this long (ms) after
#define USB_SETTLE_QUIET    (2000)                                                  // USBInitialise(), and this long with no mounts or
#define USB_SETTLE_MAX      (8000)                                                  // unmounts, but no longer than this.

#define USB_HUB_RESET_GPIO  (21)                                                    // The FE1.1s hub's reset, active low.
#define USB_TASK_CORE       (1)                                                     // TinyUSB's task runs on this core.
#define USB_TASK_PRIORITY   (5)
#define USB_QUEUE_SIZE      (32)                                                    // Reports waiting to be dispatched.
#define USB_MAX_REPORT      (64)                                                    // Longest report kept (descriptors are allocated).

void USBQueueReport(uint8_t type,uint8_t device,uint8_t instance,uint16_t vid,uint16_t pid,const uint8_t *data,uint16_t length);
void USBDispatchReport(uint8_t type,uint8_t device,uint8_t instance,uint16_t vid, uint16_t pid, uint8_t *report, uint16_t len);
void USBUpdate(void);
void USBHIDAppTask(void);
