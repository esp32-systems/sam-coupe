// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gamepad.c
//      Purpose :   Game controllers, as USB HID gamepads
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      Each SDL gamepad is made to look like a USB HID gamepad : when plugged in, a report
//      descriptor ('D') ; then a report ('G') each time it changes ; and 'U' when it's
//      unplugged. So the gamepad code decodes them as it does on the board.
//

#include <runtime.h>

#define MAXPADS     (4)

static const uint8_t descriptor[] = {                                               // The pad, as a HID report descriptor.
    0x05,0x01, 0x09,0x05, 0xA1,0x01,                                                // Generic desktop, gamepad, application
    0x05,0x09, 0x19,0x01, 0x29,0x10, 0x15,0x00, 0x25,0x01,                          // Buttons 1-16, 0-1,
    0x75,0x01, 0x95,0x10, 0x81,0x02,                                                // 16 x 1 bit.
    0x05,0x01, 0x09,0x39, 0x15,0x00, 0x25,0x07, 0x75,0x08, 0x95,0x01, 0x81,0x42,    // Hat 0-7, 8 bits, null state.
    0x09,0x30, 0x09,0x31, 0x09,0x33, 0x09,0x34,                                     // X Y Rx Ry, -127 to 127, 8 bits each.
    0x15,0x81, 0x25,0x7F, 0x75,0x08, 0x95,0x04, 0x81,0x02,
    0x09,0x32, 0x09,0x35, 0x15,0x00, 0x26,0xFF,0x00, 0x95,0x02, 0x81,0x02,          // Z Rz (the triggers), 0 to 255
    0xC0
};

static SDL_Gamepad *pads[MAXPADS];                                                  // Open SDL gamepads.
static SDL_JoystickID padIds[MAXPADS];

/**
 * @brief      Send a report for a pad.
 *
 * @param[in]  type  'D' 'G' or 'U'
 * @param[in]  n     The pad (0-3), its "USB device"
 */
static void _CTLSend(uint8_t type,int n) {
    static uint8_t packet[9];
    USBREPORT r;
    r.type = type;r.device = n + 1;r.instance = 0;
    r.vid = r.pid = 0xFFFF;
    r.data = packet;r.length = 0;
    if (type == 'D') {
        r.data = (uint8_t *)descriptor;r.length = sizeof(descriptor);
    }
    if (type == 'G') {
        SDL_Gamepad *g = pads[n];
        bool up = SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_UP);
        bool down = SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        bool left = SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        bool right = SDL_GetGamepadButton(g,SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        static const int8_t hat[3][3] = { { 7,0,1 },{ 6,8,2 },{ 5,4,3 } };          // [dy+1][dx+1], 8 is centred.
        int dx = right ? 1 : left ? -1 : 0,dy = down ? 1 : up ? -1 : 0;
        static const SDL_GamepadButton buttons[16] = {                              // Buttons 1-16 : top, right, bottom, left ;
            SDL_GAMEPAD_BUTTON_NORTH,SDL_GAMEPAD_BUTTON_EAST,SDL_GAMEPAD_BUTTON_SOUTH,SDL_GAMEPAD_BUTTON_WEST,
            SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,     // the rest as cheap pads have them (7 and 8
            SDL_GAMEPAD_BUTTON_INVALID,SDL_GAMEPAD_BUTTON_INVALID,                  // are triggers, which are axes here).
            SDL_GAMEPAD_BUTTON_BACK,SDL_GAMEPAD_BUTTON_START,SDL_GAMEPAD_BUTTON_LEFT_STICK,SDL_GAMEPAD_BUTTON_RIGHT_STICK,
            SDL_GAMEPAD_BUTTON_GUIDE,SDL_GAMEPAD_BUTTON_MISC1,SDL_GAMEPAD_BUTTON_INVALID,SDL_GAMEPAD_BUTTON_INVALID
        };
        static const SDL_GamepadAxis axes[6] = {
            SDL_GAMEPAD_AXIS_LEFTX,SDL_GAMEPAD_AXIS_LEFTY,SDL_GAMEPAD_AXIS_RIGHTX,SDL_GAMEPAD_AXIS_RIGHTY,
            SDL_GAMEPAD_AXIS_LEFT_TRIGGER,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
        };
        memset(packet,0,sizeof(packet));
        for (int i = 0;i < 16;i++) {
            if (buttons[i] != SDL_GAMEPAD_BUTTON_INVALID && SDL_GetGamepadButton(g,buttons[i])) packet[i >> 3] |= 1 << (i & 7);
        }
        packet[2] = hat[dy+1][dx+1];
        for (int i = 0;i < 6;i++) packet[3+i] = (uint8_t)(SDL_GetGamepadAxis(g,axes[i]) / (i < 4 ? 258 : 128));
        r.length = 9;
    }
    USBDispatchPacket(&r);
}

/**
 * @brief      Handle SDL gamepad events.
 *
 * @param      e     The event
 */
void CTLProcessEvent(SDL_Event *e) {
    if (e->type == SDL_EVENT_GAMEPAD_ADDED) {                                       // Plugged in : a free slot.
        for (int i = 0;i < MAXPADS;i++) {
            if (pads[i] == NULL) {
                pads[i] = SDL_OpenGamepad(e->gdevice.which);
                if (pads[i] == NULL) return;
                padIds[i] = e->gdevice.which;
                _CTLSend('D',i);_CTLSend('G',i);
                return;
            }
        }
        return;
    }
    for (int i = 0;i < MAXPADS;i++) {
        if (pads[i] != NULL) {
            bool mine = false;
            if (e->type == SDL_EVENT_GAMEPAD_REMOVED) mine = (e->gdevice.which == padIds[i]);
            if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP) mine = (e->gbutton.which == padIds[i]);
            if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) mine = (e->gaxis.which == padIds[i]);
            if (!mine) continue;
            if (e->type == SDL_EVENT_GAMEPAD_REMOVED) {
                _CTLSend('U',i);
                SDL_CloseGamepad(pads[i]);pads[i] = NULL;
            } else {
                _CTLSend('G',i);
            }
        }
    }
}
