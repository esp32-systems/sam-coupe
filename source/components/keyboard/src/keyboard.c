// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      keyboard.c
//      Purpose :   USB keyboard, US layout : a stream of characters and the state of each key.
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "keyboard_module.h"
#include "usb_keycodes.h"
#ifndef RUNTIME
#include "esp_system.h"
#include "soc/soc.h"
#include "soc/lp_system_reg.h"
//
//      The launcher (esp32-systems/loader) leaves HERE in a register that a restart doesn't change, when it starts a system.
//      MENU there makes it show its menu.
//
#define LAUNCHER_REG    LP_SYSTEM_REG_LP_STORE0_REG
#define LAUNCHER_HERE   (0x4C44484D)
#define LAUNCHER_MENU   (0x4C444D55)
#endif

#define QUEUESIZE       (64)                                                        // Characters waiting to be read.
#define REPEATDELAY     (500)                                                       // ms before a held key repeats,
#define REPEATRATE      (70)                                                        // then ms between repeats.

#define MOD_SHIFT       (KEY_MOD_LSHIFT|KEY_MOD_RSHIFT)
#define MOD_CTRL        (KEY_MOD_LCTRL|KEY_MOD_RCTRL)
#define MOD_ALT         (KEY_MOD_LALT|KEY_MOD_RALT)
#define REBOOT_MASK     (KEY_MOD_LCTRL|KEY_MOD_LALT|KEY_MOD_RALT)                   // Reboot on CTRL Alt AltGr

//
//      The main block, US layout, from KEY_A ($04) to KEY_SLASH ($38) : without and with SHIFT.
//
static const char unshifted[] = "abcdefghijklmnopqrstuvwxyz1234567890\r\x1b\x08\t -=[]\\\\;'`,./";
static const char shifted[]   = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\r\x1b\x08\t _+{}||:\"~<>?";

static uint8_t queue[QUEUESIZE];                                                    // Circular character queue.
static uint8_t queueHead,queueTail;

static bool usbDown[256];                                                           // Each USB code, modifiers as $E0-$E7.
static bool keyDown[128];                                                           // Each key, by its unshifted character.
static uint8_t modifiers;                                                           // Modifier byte of the last report.

static uint8_t repeatKey;                                                           // USB code of the key repeating, 0 if none.
static KBDKEYHANDLER keyHandler = NULL;                                             // KBDSetKeyHandler()

static uint32_t repeatTime;                                                         // When it next repeats.

/**
 * @brief      The character a key gives, US layout, nothing outside the main block.
 *
 * @param[in]  usbCode  USB key code
 * @param[in]  shift    true if SHIFT is down
 *
 * @return     The character, 0 if none.
 */
static uint8_t _KBDCharacter(uint8_t usbCode,bool shift) {
    if (usbCode == KEY_102ND) usbCode = KEY_BACKSLASH;                              // ISO keyboards' extra key, as \ |
    const unsigned int n = (unsigned int)usbCode - KEY_A;                           // (Very large, if it is before A.)
    return (n < sizeof(unshifted) - 1) ? (uint8_t)(shift ? shifted : unshifted)[n] : 0;
}

/**
 * @brief      Put the character a key gives, with the current modifiers, into the queue.
 *
 * @param[in]  usbCode  USB key code
 *
 * @return     true if it gave a character.
 */
static bool _KBDQueueKey(uint8_t usbCode) {
    uint8_t c = _KBDCharacter(usbCode,(modifiers & MOD_SHIFT) != 0);
    if ((modifiers & MOD_CTRL) != 0 && (isalpha(c) || c == '[' || c == '\\' || c == ']')) {
        c &= 0x1F;                                                                  // CTRL+A is 1, CTRL+[ is ESC.
    }
    if (c == 0) return false;
    uint8_t next = (queueTail + 1) % QUEUESIZE;
    if (next != queueHead) {                                                        // Dropped if the queue is full.
        queue[queueTail] = c;
        queueTail = next;
    }
    return true;
}

/**
 * @brief      Process a keyboard report : modifiers in byte 0, key codes from byte 2.
 *
 * @param      r     Keyboard report.
 */
static void _KBDProcessReport(USBREPORT *r) {
    if (r->length < 1) return;
    modifiers = r->data[0];

    #ifndef RUNTIME
    if ((modifiers & REBOOT_MASK) == REBOOT_MASK) {                                 // CTRL Alt AltGr reboots.
        if ((modifiers & MOD_SHIFT) != 0) REG_WRITE(LAUNCHER_REG,LAUNCHER_MENU);    // With Shift, to the launcher's menu
        esp_restart();
    }
    if ((modifiers & MOD_SHIFT) != 0 && REG_READ(LAUNCHER_REG) == LAUNCHER_HERE) {  // Shift Pause is the launcher's menu.
        for (int i = 2;i < r->length;i++) if (r->data[i] == KEY_PAUSE) { REG_WRITE(LAUNCHER_REG,LAUNCHER_MENU);esp_restart(); }
    }
    #endif

    bool wasDown[256];
    memcpy(wasDown,usbDown,sizeof(wasDown));
    memset(usbDown,0,sizeof(usbDown));
    memset(keyDown,0,sizeof(keyDown));
    for (int i = 0;i < 8;i++) {                                                     // Modifiers as their key codes.
        if (modifiers & (1 << i)) usbDown[KEY_LEFTCTRL+i] = true;
    }
    for (int j = 2;j < r->length;j++) {
        uint8_t code = r->data[j];
        if (code < KEY_A) continue;                                                 // None, or rollover error.
        usbDown[code] = true;
        uint8_t c = _KBDCharacter(code,false);
        if (c != 0) keyDown[c] = true;
        if (!wasDown[code] && _KBDQueueKey(code)) {                                 // Newly pressed : it repeats now.
            repeatKey = code;
            repeatTime = COMClock() + REPEATDELAY;
        }
    }
    if (!usbDown[repeatKey]) repeatKey = 0;                                         // Released, stop repeating.
    for (int pass = 0;pass < 2 && keyHandler != NULL;pass++) {                      // Modifiers first, so they are right for
        for (int code = pass ? 0 : KEY_LEFTCTRL;code < (pass ? KEY_LEFTCTRL : 256);code++) { // the others.
            if (usbDown[code] != wasDown[code]) keyHandler(code,modifiers,usbDown[code]);
        }
    }
}

/**
 * @brief      USB report handler.
 *
 * @param      r     USB HID report
 *
 * @return     false, it is not consumed.
 */
static bool _KBDReportHandler(USBREPORT *r) {
    if (r->type == 'K') _KBDProcessReport(r);
    return false;
}

/**
 * @brief      Repeat the last key pressed while it is held.
 */
static void _KBDUpdate(void) {
    if (repeatKey != 0 && COMClock() >= repeatTime) {
        _KBDQueueKey(repeatKey);
        repeatTime = COMClock() + REPEATRATE;
    }
}

/**
 * @brief      Start the keyboard (and the USB). Can be called more than once.
 */
void KBDInitialise(void) {
    static bool isInitialised = false;
    if (isInitialised) return;
    isInitialised = true;
    COMInitialise();
    USBInitialise();
    queueHead = queueTail = 0;
    memset(usbDown,0,sizeof(usbDown));
    memset(keyDown,0,sizeof(keyDown));
    modifiers = repeatKey = 0;
    USBInstallHandler(_KBDReportHandler);
    COMAddUpdateFunction(_KBDUpdate);
}

/**
 * @brief      Get the next character typed.
 *
 * @return     The character, 0 if there is none.
 */
uint8_t KBDGetKey(void) {
    if (queueHead == queueTail) return 0;
    uint8_t c = queue[queueHead];
    queueHead = (queueHead + 1) % QUEUESIZE;
    return c;
}

/**
 * @brief      Check if a character is waiting.
 *
 * @return     true if KBDGetKey() has one.
 */
bool KBDIsKeyAvailable(void) {
    return queueHead != queueTail;
}

/**
 * @brief      Check if a key is held down.
 *
 * @param[in]  key   The character it gives without SHIFT (letters either case), or KBD_MODIFIER
 *                   for any SHIFT, CTRL or ALT.
 *
 * @return     true if it is down.
 */
bool KBDIsKeyDown(uint8_t key) {
    if (key == KBD_MODIFIER) return (modifiers & (MOD_SHIFT|MOD_CTRL|MOD_ALT)) != 0;
    if (key >= 128) return false;
    return keyDown[tolower(key)];
}

/**
 * @brief      Check if a key is down by its USB code, any key, modifiers as $E0-$E7. This is
 *             for the debugger's function keys : programs should use KBDIsKeyDown().
 *
 * @param[in]  usbCode  USB key code
 *
 * @return     true if it is down.
 */
bool KBDIsUSBKeyDown(uint8_t usbCode) {
    return usbDown[usbCode];
}

void KBDSetKeyHandler(KBDKEYHANDLER handler) { keyHandler = handler; }

/**
 * @brief      Hold keys, as if a keyboard had said so. They stay until this is called again, or
 *             a real keyboard's keys change.
 *
 * @param[in]  modifierBits  Modifier byte of a USB report
 * @param[in]  codes         USB codes of the other keys
 * @param[in]  count         How many, 6 at most
 */
void KBDHoldKeys(uint8_t modifierBits,const uint8_t *codes,int count) {
    uint8_t packet[8] = { modifierBits };
    for (int i = 0;i < count && i < 6;i++) packet[2+i] = codes[i];
    USBREPORT report = { .type = 'K',.data = packet,.length = 8 };
    _KBDProcessReport(&report);
}
