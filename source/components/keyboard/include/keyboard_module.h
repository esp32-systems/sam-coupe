// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      keyboard_module.h
//      Purpose :   USB keyboard, US layout : a stream of characters and the state of each key.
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
#include <ctype.h>

#include "common_module.h"
#include "usb_module.h"

//
//      Keys are known by the character they give without SHIFT (US layout) : 'a'-'z', '0'-'9',
//      ' ', the punctuation keys, KBD_RETURN, KBD_BACKSPACE, KBD_TAB and KBD_ESCAPE. Any SHIFT,
//      CTRL or ALT key is the one key KBD_MODIFIER.
//
#define KBD_BACKSPACE   (8)
#define KBD_TAB         (9)
#define KBD_RETURN      (13)
#define KBD_ESCAPE      (27)
#define KBD_MODIFIER    (0x80)

void KBDInitialise(void);
APIX uint8_t KBDGetKey(void);
APIX bool KBDIsKeyAvailable(void);
APIX bool KBDIsKeyDown(uint8_t key);
APIX bool KBDIsUSBKeyDown(uint8_t usbCode);
//
//      Called for every key that goes down or up, modifiers ($E0-$E7) too.
//
typedef void (*KBDKEYHANDLER)(uint8_t usbCode,uint8_t modifierBits,bool isDown);
void KBDSetKeyHandler(KBDKEYHANDLER handler);
void KBDHoldKeys(uint8_t modifierBits,const uint8_t *codes,int count);              // As if a keyboard did (control.py)
