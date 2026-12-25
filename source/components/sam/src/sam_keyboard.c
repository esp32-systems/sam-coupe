// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sam_keyboard.c
//      Purpose :   The keyboard, joysticks, mouse, and typing by itself
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are 9 rows of 8 keys. The high byte of the port chooses rows 0 to 7 by which bits are low, and row 8 when none is.
//      The joysticks are the digits : 6 to 0, and 1 to 5. The mouse is read in row 8, four bits at a time.
//
//      Letters and digits, and what is over the digits, are where the SAM has them. The PC's others give the same character.
//
//          Ctrl SYMBOL     Left Alt CNTRL      Right Alt, Insert EDIT      Home INV        F10 F0
//

#include <string.h>
#include "common_module.h"
#include "sam_module.h"
#include "keyboard_module.h"
#include "hid_module.h"
#include "usb_keycodes.h"

#define QUIET           (10)                                                        // Frames
#define S               (0x80)                                                      // With SHIFT
#define Y               (0x100)                                                     // With SYMBOL
#define SAME            (0xFFF)                                                     // Shifted, it is the same key with SHIFT
#define K(row,bit)      ((row) * 8 + (bit))
#define K_SHIFT         K(0,0)
#define K_SYMBOL        K(7,1)

static const uint8_t letters[26] = {                                                // A to Z
    K(1,0),K(7,4),K(0,3),K(1,2),K(2,2),K(1,3),K(1,4),K(6,4),K(5,2),K(6,3),K(6,2),K(6,1),K(7,2),
    K(7,3),K(5,1),K(5,0),K(2,0),K(2,3),K(1,1),K(2,4),K(5,3),K(0,4),K(2,1),K(0,2),K(5,4),K(0,1)
};
static const uint8_t digits[10] = { K(4,0),K(3,0),K(3,1),K(3,2),K(3,3),K(3,4),K(4,4),K(4,3),K(4,2),K(4,1) };

static const struct { uint8_t key;uint16_t code,shifted; } keyMap[] = {
    { KEY_ENTER,K(6,0),SAME },{ KEY_KPENTER,K(6,0),SAME },{ KEY_SPACE,K(7,0),SAME },{ KEY_ESC,K(3,5),SAME },{ KEY_TAB,K(3,6),SAME },
    { KEY_CAPSLOCK,K(3,7),SAME },{ KEY_BACKSPACE,K(4,7),SAME },{ KEY_DELETE,K(4,7)|S,SAME },
    { KEY_UP,K(8,1),SAME },{ KEY_DOWN,K(8,2),SAME },{ KEY_LEFT,K(8,3),SAME },{ KEY_RIGHT,K(8,4),SAME },
    { KEY_LEFTALT,K(8,0),SAME },{ KEY_RIGHTALT,K(6,7),SAME },{ KEY_INSERT,K(6,7),SAME },{ KEY_HOME,K(7,7),SAME },
    { KEY_LEFTCTRL,K_SYMBOL,SAME },{ KEY_RIGHTCTRL,K_SYMBOL,SAME },
    { KEY_F1,K(0,5),SAME },{ KEY_F2,K(0,6),SAME },{ KEY_F3,K(0,7),SAME },{ KEY_F4,K(1,5),SAME },{ KEY_F5,K(1,6),SAME },
    { KEY_F6,K(1,7),SAME },{ KEY_F7,K(2,5),SAME },{ KEY_F8,K(2,6),SAME },{ KEY_F9,K(2,7),SAME },{ KEY_F10,K(5,7),SAME },
    { KEY_KP1,K(0,5),SAME },{ KEY_KP2,K(0,6),SAME },{ KEY_KP3,K(0,7),SAME },{ KEY_KP4,K(1,5),SAME },{ KEY_KP5,K(1,6),SAME },
    { KEY_KP6,K(1,7),SAME },{ KEY_KP7,K(2,5),SAME },{ KEY_KP8,K(2,6),SAME },{ KEY_KP9,K(2,7),SAME },{ KEY_KP0,K(5,7),SAME },
    { KEY_MINUS,K(4,5),K(5,5)|S },{ KEY_EQUAL,K(5,5),K(4,6) },{ KEY_COMMA,K(7,5),K(2,0)|Y },{ KEY_DOT,K(7,6),K(2,1)|Y },
    { KEY_SLASH,K(4,5)|S,K(0,2)|Y },{ KEY_SEMICOLON,K(6,5),K(6,6) },{ KEY_APOSTROPHE,K(4,3)|S,K(5,6) },
    { KEY_LEFTBRACE,K(2,3)|Y,K(1,3)|Y },{ KEY_RIGHTBRACE,K(2,4)|Y,K(1,4)|Y },{ KEY_BACKSLASH,K(7,7)|S,SAME },
    { KEY_HASHTILDE,K(3,2)|S,K(4,0)|S },{ KEY_KPASTERISK,K(4,6)|S,SAME },{ KEY_KPPLUS,K(4,6),SAME },{ KEY_KPMINUS,K(4,5),SAME }
};

static uint8_t rows[9];                                                             // What is down
static uint8_t pads[2],held[2];

// *******************************************************************************************
//
//                                          Typing
//
// *******************************************************************************************

#define DOWN_FRAMES     (4)
#define KEY_FRAMES      (8)
#define LINE_FRAMES     (20)                                                        // After RETURN, for BASIC to do it

static char typing[2048];
static int typeAt = -1,typeFrame = 0;                                               // -1 : not typing

void KEYType(const char *text) {
    strncpy(typing,text,sizeof(typing) - 1);
    typeAt = typeFrame = 0;
}
bool KEYIsTyping(void) { return typeAt >= 0; }

static int _Code(char c) {
    static const struct { char c;uint16_t code; } others[] = {
        { '\n',K(6,0) },{ ' ',K(7,0) },{ KEY_BOOT,K(2,7) },{ '-',K(4,5) },{ '/',K(4,5)|S },{ '+',K(4,6) },{ '*',K(4,6)|S },
        { '=',K(5,5) },{ '_',K(5,5)|S },{ '"',K(5,6) },{ ',',K(7,5) },{ '.',K(7,6) },{ ';',K(6,5) },{ ':',K(6,6) },
        { '<',K(2,0)|Y },{ '>',K(2,1)|Y },{ '[',K(2,3)|Y },{ ']',K(2,4)|Y },{ '{',K(1,3)|Y },{ '}',K(1,4)|Y },{ '?',K(0,2)|Y },
        { '^',K(6,4)|Y },{ '\\',K(7,7)|S }
    };
    static const char over[] = "~!@#$%&'()";                                        // Over 0 to 9
    if (c >= 'a' && c <= 'z') return letters[c - 'a'];
    if (c >= 'A' && c <= 'Z') return letters[c - 'A'] | S;
    if (c >= '0' && c <= '9') return digits[c - '0'];
    for (unsigned i = 0;i < sizeof(others) / sizeof(others[0]);i++) if (others[i].c == c) return others[i].code;
    const char *p = strchr(over,c);
    return (p != NULL && c != '\0') ? digits[p - over] | S : -1;
}

/**
 * @return     The key that is being typed, or -1
 */
static int _Typed(void) {
    if (typeAt < 0) return -1;
    const char c = typing[typeAt];
    if (c == '\0') { typeAt = -1;return -1; }
    const int code = (typeFrame < DOWN_FRAMES) ? _Code(c) : -1;
    if (++typeFrame >= ((c == '\n') ? LINE_FRAMES : KEY_FRAMES)) { typeFrame = 0;typeAt++; }
    return code;
}

// *******************************************************************************************
//
//                                      What is pressed
//
// *******************************************************************************************

static void _Press(int key) { rows[(key & 0x7F) >> 3] |= 1 << (key & 7); }

void KEYSetJoystick(int n,uint8_t bits) { pads[n] = bits; }
void KEYHoldJoystick(int n,uint8_t bits) { held[n] = bits; }

static void _Joysticks(void) {
    static const uint8_t keys[2][5] = { { 6,7,9,8,0 },{ 1,2,4,3,5 } };              // Left, right, up, down, fire
    for (int n = 0;n < 2;n++) for (int i = 0;i < 5;i++) if ((pads[n] | held[n]) & (1 << i)) _Press(digits[keys[n][i]]);
}

void KEYUpdate(void) {
    bool isShift = KBDIsUSBKeyDown(KEY_LEFTSHIFT) || KBDIsUSBKeyDown(KEY_RIGHTSHIFT);
    const bool wasShift = isShift;
    bool isSymbol = false;
    memset(rows,0,sizeof(rows));
    for (int i = 0;i < 26;i++) if (KBDIsUSBKeyDown(KEY_A + i)) _Press(letters[i]);
    for (int i = 0;i < 10;i++) if (KBDIsUSBKeyDown(KEY_1 + i)) _Press(digits[(i + 1) % 10]);
    for (unsigned i = 0;i < sizeof(keyMap) / sizeof(keyMap[0]);i++) if (KBDIsUSBKeyDown(keyMap[i].key)) {
        if (wasShift && keyMap[i].shifted == SAME) { _Press(keyMap[i].code);continue; }
        const int code = wasShift ? keyMap[i].shifted : keyMap[i].code;
        _Press(code);
        isShift = (code & S) != 0;isSymbol |= (code & Y) != 0;
    }
    _Joysticks();
    static int quiet = 0;                                                           // It doesn't look while it uses a disk.
    quiet = DSKIsBusy() ? 0 : quiet + 1;
    const int typed = (quiet < QUIET && typeFrame == 0) ? -1 : _Typed();             // (Not in the middle of a key.)
    if (typed >= 0) { _Press(typed);isShift |= (typed & S) != 0;isSymbol |= (typed & Y) != 0; }
    if (isShift) _Press(K_SHIFT);
    if (isSymbol) _Press(K_SYMBOL);
}

// *******************************************************************************************
//
//                                         The mouse
//
// *******************************************************************************************

#define MOUSE_FORGETS   (SAM_CLOCK / 1000000 * 50)                                  // T-states, after which it starts again

static bool hasMouse = true;
void KEYSetMouse(bool isIn) { hasMouse = isIn; }
bool KEYGetMouse(void) { return hasMouse; }

/**
 * @brief      The next four bits : two of nothing, the buttons, then how far it has moved, up and then right.
 */
static uint8_t _Mouse(int64_t now) {
    static uint8_t bits[9];
    static int at = 0;
    static int64_t last = 0;
    static int32_t wasX = 0,wasY = 0;
    int32_t x,y,sx,sy,buttons = 0;
    if (!hasMouse) return 0xFF;                                                     // (It is there before it moves, as programs look first.)
    HIDGetMouseMovement(&x,&y);
    if (now - last > MOUSE_FORGETS) at = 0;
    last = now;
    if (at < 2) { at++;return 0xFF; }
    if (at == 2) {
        HIDGetMouseStatus(&sx,&sy,&buttons);
        const int dx = x - wasX,dy = wasY - y;
        wasX = x;wasY = y;
        bits[2] = 0xFF ^ ((buttons & 1) | ((buttons & 4) >> 1) | ((buttons & 2) << 1)); // Left, middle, right
        for (int i = 0;i < 3;i++) { bits[3 + i] = 0xF0 | ((dy >> (8 - i * 4)) & 15);bits[6 + i] = 0xF0 | ((dx >> (8 - i * 4)) & 15); }
    }
    const uint8_t d = bits[at++];
    if (at == 9) at = 1;
    return d;
}

uint8_t KEYRead(uint8_t high,int64_t now) {
    uint8_t d = 0xFF;
    if (high == 0xFF) return ~rows[8] & _Mouse(now);
    for (int i = 0;i < 8;i++) if (!(high & (1 << i))) d &= ~rows[i];
    return d;
}
