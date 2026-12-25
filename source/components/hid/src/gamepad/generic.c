// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      generic.c
//      Purpose :   Gamepads : any HID gamepad, from its report descriptor, up to 4 of them
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      When a HID device that is not a keyboard or mouse is plugged in, the USB code passes
//      on its report descriptor ('D'). If it describes a gamepad (or the pad is in the quirk
//      table) it is given the first free player slot, and its reports ('G') are decoded into
//      that player's HIDGAMEPAD. Unplugging it ('U') frees the slot. With no pad as player 0, the keyboard stands in.
//      See documents/library/gamepad.md.
//

#include "hid_module.h"
#include "hid_module_local.h"

//#define HID_MONITOR                                                               // Log the bytes of reports that change.

#define MAXMONITORPACKETSIZE    (64)                                                // Max size of trackable data packets.
#define min(a,b) (((a) < (b)) ? (a):(b))

typedef struct _PadSlot {                                                           // A player.
    bool            inUse;
    uint8_t         device,instance;                                                // The USB interface that is this pad.
    uint8_t         a,b,x,y;                                                        // Button numbers for A B X Y.
    HIDPADDRIVER    driver;                                                         // Its own driver, or NULL.
    bool            sticksZ;                                                        // Z and Rz are the right stick.
    HIDLAYOUT       layout;                                                         // Fields, from the report descriptor.
    HIDGAMEPAD      pad;                                                            // What it says.
} PADSLOT;

//
//      Pads that need help. Buttons are those of the HID descriptor, numbered from 1 ; the
//      default is the common layout of cheap pads (1 top, 2 right, 3 bottom, 4 left).
//
static const HIDQUIRK quirks[] = {
    { 0x081F,0xE401, 0,0,0,0, HIDGeneric_081f_e401 },                               // SNES style pad (sold by Olimex)
    { 0x054C,0x05C4, 3,2,4,1, NULL,true },                                          // Sony DualShock 4 (1st version)
    { 0x054C,0x09CC, 3,2,4,1, NULL,true },                                          // Sony DualShock 4 (2nd version)
    { 0x054C,0x0CE6, 3,2,4,1, NULL,true },                                          // Sony DualSense
    { 0 }
};

static PADSLOT slot[HID_MAX_GAMEPADS];
static HIDGAMEPAD keyboardPad;                                                      // Player 0's stand in.

#ifdef HID_MONITOR
static void _HIDMonitorDevice(USBREPORT *r);
#endif

/**
 * @brief      No gamepads plugged in.
 */
void HIDGamepadInitialise(void) {
    memset(slot,0,sizeof(slot));
}

/**
 * @brief      Find the slot of a USB interface.
 *
 * @param      r     A report from it
 *
 * @return     The slot, or NULL.
 */
static PADSLOT *_HIDFindSlot(USBREPORT *r) {
    for (int i = 0;i < HID_MAX_GAMEPADS;i++) {
        if (slot[i].inUse && slot[i].device == r->device && slot[i].instance == r->instance) return &slot[i];
    }
    return NULL;
}

/**
 * @brief      A HID interface that isn't a keyboard or mouse : make it a player if it's a pad.
 *
 * @param      r     Its report descriptor
 */
static void _HIDMount(USBREPORT *r) {
    PADSLOT *s = NULL;
    for (int i = 0;i < HID_MAX_GAMEPADS && s == NULL;i++) {                         // Find a free player.
        if (!slot[i].inUse) s = &slot[i];
    }
    if (s == NULL) return;
    const HIDQUIRK *q = quirks;
    while (q->vid != 0 && (q->vid != r->vid || q->pid != r->pid)) q++;
    bool isPad = HIDParseDescriptor(r->data,r->length,&s->layout);
    if (!isPad && q->driver == NULL) {
        LOG("HID %04x:%04x is not a gamepad",r->vid,r->pid);
        return;
    }
    s->inUse = true;s->device = r->device;s->instance = r->instance;
    s->driver = q->driver;
    bool has[HF_KINDS] = { false };                                                 // Which axes are the right stick : Z and Rz,
    for (int i = 0;i < s->layout.count;i++) has[s->layout.field[i].kind] = true;    // unless it has Rx and Ry (and then Z and Rz
    s->sticksZ = q->sticksZ || !(has[HF_RX] && has[HF_RY]);                         // are triggers). Sony's are the other way.
    s->a = q->a ? q->a : 2;s->b = q->b ? q->b : 3;                                  // A right, B bottom, X top, Y left.
    s->x = q->x ? q->x : 1;s->y = q->y ? q->y : 4;
    memset(&s->pad,0,sizeof(HIDGAMEPAD));
    s->pad.connected = true;
    LOG("Gamepad %04x:%04x is player %d",r->vid,r->pid,(int)(s - slot));
}

/**
 * @brief      Read a field from a report.
 *
 * @param[in]  d     Report data (after the ID)
 * @param[in]  len   Its length
 * @param      f     The field
 * @param      v     Set to its value
 *
 * @return     false if the report is too short.
 */
static bool _HIDReadField(const uint8_t *d,int len,HIDFIELD *f,int32_t *v) {
    if (f->bit + f->size > len * 8) return false;
    uint32_t u = 0;
    for (int i = 0;i < f->size;i++) {
        int b = f->bit + i;
        if (d[b >> 3] & (1 << (b & 7))) u |= (1u << i);
    }
    if (f->min < 0 && f->size < 32 && (u & (1u << (f->size-1)))) u |= ~0u << f->size; // Signed : sign extend.
    *v = (int32_t)u;
    return true;
}

/**
 * @brief      An axis as -1, 0 or 1 : the bottom and top thirds of its range.
 */
static int _HIDAxis(int32_t v,HIDFIELD *f) {
    int32_t span = f->max - f->min;
    if (span <= 0) return 0;
    if (v < f->min + span / 3) return -1;
    if (v > f->max - span / 3) return 1;
    return 0;
}

/**
 * @brief      A stick's axis, as -128 to 127.
 */
static int8_t _HIDStick(int32_t v,HIDFIELD *f) {
    int64_t span = (int64_t)f->max - f->min;
    if (span <= 0) return 0;
    int n = (int)(((int64_t)v - f->min) * 255 / span) - 128;
    return (n < -128) ? -128 : (n > 127) ? 127 : (n == -1) ? 0 : n;                 // (127 of 0-255 is the middle too.)
}

/**
 * @brief      A trigger, as 0 to 255.
 */
static uint8_t _HIDTrigger(int32_t v,HIDFIELD *f) {
    int64_t span = (int64_t)f->max - f->min;
    int n = (span <= 0) ? 0 : (int)(((int64_t)v - f->min) * 255 / span);
    return (n < 0) ? 0 : (n > 255) ? 255 : n;
}

/**
 * @brief      The buttons as HIDPAD_ values : those the pad has its own fields for are added
 *             to the others.
 *
 * @param      p         The pad, its D-pad and 4 buttons done
 * @param[in]  others    The other buttons
 */
static void _HIDSetButtons(HIDGAMEPAD *p,uint16_t others) {
    p->buttons = others | (p->b ? HIDPAD_A : 0) | (p->a ? HIDPAD_B : 0) | (p->y ? HIDPAD_X : 0) | (p->x ? HIDPAD_Y : 0) |
                 (p->dx < 0 ? HIDPAD_LEFT : 0) | (p->dx > 0 ? HIDPAD_RIGHT : 0) |
                 (p->dy < 0 ? HIDPAD_UP : 0) | (p->dy > 0 ? HIDPAD_DOWN : 0);
}

/**
 * @brief      Decode a report from its descriptor's fields.
 *
 * @param      s     The pad's slot
 * @param      r     The report
 */
static void _HIDDecode(PADSLOT *s,USBREPORT *r) {
    const uint8_t *d = r->data;int len = r->length;
    uint8_t id = 0;
    if (s->layout.usesIds) {                                                        // First byte is the report ID.
        if (len < 1) return;
        id = *d++;len--;
    }
    bool found = false;
    bool hasPad = false;                                                            // It has a D-pad, not only a stick.
    int32_t trigger[2] = { -1,-1 };
    HIDGAMEPAD *p = &s->pad;
    int axisX = 0,axisY = 0,hatX = 0,hatY = 0,padX = 0,padY = 0;
    uint16_t buttons = 0;
    for (int i = 0;i < s->layout.count;i++) {
        HIDFIELD *f = &s->layout.field[i];
        int32_t v;
        if (f->reportId != id || !_HIDReadField(d,len,f,&v)) continue;
        found = true;
        switch(f->kind) {
            case HF_X:      p->lx = _HIDStick(v,f);if (_HIDAxis(v,f)) axisX = _HIDAxis(v,f);break; // Any X or Y off centre : some pads have
            case HF_Y:      p->ly = _HIDStick(v,f);if (_HIDAxis(v,f)) axisY = _HIDAxis(v,f);break; // several, the others constant.
            case HF_HAT: {                                                          // Hat : 8 directions clockwise from up,
                hasPad = true;
                int32_t n = f->max - f->min + 1;                                    // out of range is centred.
                if (v >= f->min && v <= f->max && (n == 8 || n == 4)) {
                    int dir = (v - f->min) * (8 / n);
                    static const int8_t hx[8] = { 0,1,1,1,0,-1,-1,-1 };
                    static const int8_t hy[8] = { -1,-1,0,1,1,1,0,-1 };
                    hatX = hx[dir];hatY = hy[dir];
                }
                break;
            }
            case HF_Z:      if (s->sticksZ) p->rx = _HIDStick(v,f); else trigger[0] = _HIDTrigger(v,f);break;
            case HF_RZ:     if (s->sticksZ) p->ry = _HIDStick(v,f); else trigger[1] = _HIDTrigger(v,f);break;
            case HF_RX:     if (s->sticksZ) trigger[0] = _HIDTrigger(v,f); else p->rx = _HIDStick(v,f);break;
            case HF_RY:     if (s->sticksZ) trigger[1] = _HIDTrigger(v,f); else p->ry = _HIDStick(v,f);break;
            case HF_BRAKE:  trigger[0] = _HIDTrigger(v,f);break;
            case HF_ACCELERATOR: trigger[1] = _HIDTrigger(v,f);break;
            case HF_UP:     hasPad = true;if (v != 0) padY = -1;break;
            case HF_DOWN:   if (v != 0) padY = 1;break;
            case HF_LEFT:   if (v != 0) padX = -1;break;
            case HF_RIGHT:  if (v != 0) padX = 1;break;
            case HF_BUTTON: if (v != 0) buttons |= 1 << (f->button-1);break;
        }
    }
    if (!found) return;                                                             // Some other report.
    p->dx = hatX ? hatX : padX ? padX : axisX;                                      // Hat, then D-pad usages, then X and Y.
    p->dy = hatY ? hatY : padY ? padY : axisY;
    p->a = (buttons >> (s->a-1)) & 1;p->b = (buttons >> (s->b-1)) & 1;
    p->x = (buttons >> (s->x-1)) & 1;p->y = (buttons >> (s->y-1)) & 1;
    static const struct { uint8_t button;uint16_t value; } others[] = {             // The usual numbers of the rest
        { 5,HIDPAD_LB },{ 6,HIDPAD_RB },{ 9,HIDPAD_VIEW },{ 10,HIDPAD_MENU },
        { 11,HIDPAD_LS },{ 12,HIDPAD_RS },{ 13,HIDPAD_GUIDE },{ 14,HIDPAD_SHARE }
    };
    uint16_t more = 0;
    for (int i = 0;i < 8;i++) if (buttons & (1 << (others[i].button - 1))) more |= others[i].value;
    p->lt = (trigger[0] >= 0) ? trigger[0] : (buttons & 0x40) ? 255 : 0;            // Triggers that are only buttons 7 and 8
    p->rt = (trigger[1] >= 0) ? trigger[1] : (buttons & 0x80) ? 255 : 0;
    _HIDSetButtons(p,more);
    if (hasPad) {                                                                   // The D-pad's bits are the D-pad only.
        int x = hatX ? hatX : padX,y = hatY ? hatY : padY;
        p->buttons &= ~(HIDPAD_UP | HIDPAD_DOWN | HIDPAD_LEFT | HIDPAD_RIGHT);
        p->buttons |= (x < 0 ? HIDPAD_LEFT : 0) | (x > 0 ? HIDPAD_RIGHT : 0) | (y < 0 ? HIDPAD_UP : 0) | (y > 0 ? HIDPAD_DOWN : 0);
    } else p->lx = p->ly = 0;                                                       // (X and Y are its D-pad, not a stick.)
}

/**
 * @brief      Handle the reports of HID devices that aren't keyboards or mice.
 *
 * @param      r     'D' report descriptor, 'G' report, 'U' unplugged.
 */
void HIDProcessGenericReport(USBREPORT *r) {
    PADSLOT *s = _HIDFindSlot(r);
    switch(r->type) {
        case 'D':
            if (s != NULL) s->inUse = false;                                        // Shouldn't be, but just in case.
            _HIDMount(r);break;
        case 'U':
            if (s != NULL) {
                s->inUse = false;
                LOG("Gamepad player %d unplugged",(int)(s - slot));
            }
            break;
        case 'G':
            #ifdef HID_MONITOR
            _HIDMonitorDevice(r);
            #endif
            if (s == NULL) break;
            if (s->driver != NULL) {
                s->pad.buttons = 0;                                                 // (It sets those that aren't A, B, X, Y)
                (*s->driver)(r,&s->pad);
                _HIDSetButtons(&s->pad,s->pad.buttons);
            } else {
                _HIDDecode(s,r);
            }
            break;
    }
}

/**
 * @brief      Read a gamepad
 *
 * @param[in]  player  Player number (0-3)
 *
 * @return     The gamepad, or NULL if there isn't one. Player 0 without a pad is the keyboard.
 */
HIDGAMEPAD *HIDReadGamepad(uint32_t player) {
    if (player >= HID_MAX_GAMEPADS) return NULL;
    if (slot[player].inUse) return &slot[player].pad;
    if (player != 0) return NULL;
    HIDGAMEPAD *gp = &keyboardPad;                                                  // Player 0 : the keyboard.
    gp->connected = false;
    gp->dx = gp->dy = 0;
    gp->a = KBDIsKeyDown('k');gp->b = KBDIsKeyDown('m');                            // ABXY are KMIJ similar diamond
    gp->x = KBDIsKeyDown('i');gp->y = KBDIsKeyDown('j');
    if (KBDIsKeyDown('a')) gp->dx = -1;                                             // WASD keypad.
    if (KBDIsKeyDown('d')) gp->dx = 1;
    if (KBDIsKeyDown('w')) gp->dy = -1;
    if (KBDIsKeyDown('s')) gp->dy = 1;
    _HIDSetButtons(gp,0);
    return gp;
}

#ifdef HID_MONITOR
/**
 * @brief      Debugger / Packet analysis of input data from generic device.
 *
 * @param      r     USB Report
 */
static void _HIDMonitorDevice(USBREPORT *r) {
    static uint8_t lastPacket[MAXMONITORPACKETSIZE];                                // Last data packet received
    static uint8_t lastPacketSize;
    static bool    acceptedPacket = false;                                          // False when no packet yet received
    if (acceptedPacket) {                                                           // Need something to compare against.
        int compSize = min(r->length,min(lastPacketSize,MAXMONITORPACKETSIZE));     // How much data to compare.
        for (int i = 0;i < compSize;i++) {                                          // Scan for changed data.
            if (r->data[i] != lastPacket[i]) {
                LOG("ID:%04x:%04x Offset:%d Was:$%02x [%08b] Now:$%02x [%08b]",r->vid,r->pid,i,lastPacket[i],lastPacket[i],r->data[i],r->data[i]);
            }
        }
    }
    lastPacketSize = min(r->length,MAXMONITORPACKETSIZE);                           // Update the last packet record, so we can compare it :)
    acceptedPacket = true;
    for (int i = 0;i < lastPacketSize;i++) {
        lastPacket[i] = r->data[i];
    }
}
#endif
