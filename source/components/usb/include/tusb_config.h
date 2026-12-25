// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tusb_config.h
//      Purpose :   TinyUSB configuration : a host, on the ESP32-P4's high speed port.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The board's four USB-A sockets are on a high speed hub (FE1.1s), on the P4's high
//      speed port (TinyUSB's root hub port 1). Keyboards, mice and gamepads are low or
//      full speed, so TinyUSB reaches them through the hub's transaction translator, with
//      split transactions.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"                                                          // For USESDCARD

#define CFG_TUSB_MCU                OPT_MCU_ESP32P4
#define CFG_TUSB_OS                 OPT_OS_FREERTOS
#define CFG_TUSB_OS_INC_PATH        freertos/
#define CFG_TUSB_DEBUG              0

#define BOARD_TUH_RHPORT            1                                               // OTG HS
#define BOARD_TUH_MAX_SPEED         OPT_MODE_HIGH_SPEED
#define CFG_TUSB_RHPORT1_MODE       (OPT_MODE_HOST | OPT_MODE_HIGH_SPEED)

#define CFG_TUH_ENABLED             1
#define CFG_TUH_MAX_SPEED           BOARD_TUH_MAX_SPEED
#define CFG_TUH_MEM_SECTION
#define CFG_TUH_MEM_ALIGN           __attribute__ ((aligned(64)))                   // The data cache line : DMA.

#define CFG_TUH_ENUMERATION_BUFSIZE 1024                                            // Gamepad report descriptors (DS4 ~500)
#define CFG_TUH_HUB                 2                                               // The board's hub, and one more.
#define CFG_TUH_DEVICE_MAX          (4 * CFG_TUH_HUB + 1)
#define CFG_TUH_HID                 (3 * CFG_TUH_DEVICE_MAX)                        // Keyboard + mouse devices can have 3-4 HID interfaces
#define CFG_TUH_HID_EPIN_BUFSIZE    64
#define CFG_TUH_HID_EPOUT_BUFSIZE   64
#define CFG_TUH_MSC                 (USESDCARD ? 0 : 1)                             // A USB key, if storage is on one.
#define CFG_TUH_CDC                 0
#define CFG_TUH_VENDOR              0
