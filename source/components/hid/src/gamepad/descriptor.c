// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      descriptor.c
//      Purpose :   Decode a HID report descriptor into the fields of a gamepad's reports
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

//
//      A HID device describes its reports in its report descriptor : a list of items, each
//      a prefix byte (size, type, tag) and 0-4 bytes of data. Global items (usage page,
//      logical range, report size, count, ID) carry on until changed ; local items (usages)
//      apply to the next main item ; main items are Input, Output, Feature and the
//      collections. See the USB "Device Class Definition for HID" 6.2.2.
//
//      Only the inputs inside an application collection that is a joystick, gamepad or
//      multi axis controller are kept, and of those only the ones a gamepad has :
//      the axes (many pads send the D-pad as X and Y), the hat switch, the D-pad usages
//      and buttons 1-16 (which are A, B, X and Y depends on the pad). Anything else (a
//      keyboard's media keys, a mouse) is not a gamepad.
//

#include "hid_module.h"
#include "hid_module_local.h"

#define PAGE_DESKTOP    (0x01)                                                      // Usage pages
#define PAGE_SIMULATION (0x02)
#define PAGE_BUTTON     (0x09)

typedef struct _Globals {                                                           // The global items in force.
    uint16_t page;
    int32_t  min,max;                                                               // Logical range (max as written, signed)
    uint32_t maxUnsigned;                                                           // and unsigned, for devices that write 255 as $FF.
    uint32_t size,count;                                                            // Report size (bits) and count.
    uint8_t  id;                                                                    // Report ID (0 : none)
} GLOBALS;

/**
 * @brief      The field kind for a usage, or -1 if it isn't one a gamepad needs.
 *
 * @param[in]  usage   Usage page (high 16 bits) and usage
 * @param      button  Set to the button number for a button
 */
static int _HIDFieldKind(uint32_t usage,uint8_t *button) {
    uint16_t page = usage >> 16,id = usage & 0xFFFF;
    if (page == PAGE_DESKTOP) {
        if (id == 0x30 || id == 0x31) return HF_X + (id - 0x30);                    // X Y
        if (id >= 0x32 && id <= 0x35) return HF_Z + (id - 0x32);                    // Z Rx Ry Rz
        if (id == 0x39) return HF_HAT;
        if (id >= 0x90 && id <= 0x93) return HF_UP + (id - 0x90);                   // D-pad up, down, right, left
    }
    if (page == PAGE_SIMULATION && id == 0xC5) return HF_BRAKE;                     // Triggers, on Xbox pads by Bluetooth
    if (page == PAGE_SIMULATION && id == 0xC4) return HF_ACCELERATOR;               // and others
    if (page == PAGE_BUTTON && id >= 1 && id <= 16) {
        *button = id;
        return HF_BUTTON;
    }
    return -1;
}

/**
 * @brief      Decode a report descriptor.
 *
 * @param[in]  d       The descriptor
 * @param[in]  len     Its length in bytes
 * @param      layout  The fields found
 *
 * @return     true if it is a gamepad, with fields that can be read.
 */
bool HIDParseDescriptor(const uint8_t *d,int len,HIDLAYOUT *layout) {
    static uint16_t offset[256];                                                    // Bits so far in each input report.
    GLOBALS g,stack[4];                                                             // Globals, and Push/Pop.
    int sp = 0;
    uint32_t usage[16],usageMin = 0,usageMax = 0;                                   // Locals : usages, or a range of them.
    int usageCount = 0;
    bool range = false;
    int depth = 0,padDepth = -1;                                                    // Collections, and the gamepad's.

    memset(layout,0,sizeof(HIDLAYOUT));
    memset(offset,0,sizeof(offset));
    memset(&g,0,sizeof(g));
    int i = 0;
    while (i < len) {
        uint8_t prefix = d[i++];
        if (prefix == 0xFE) {                                                       // Long item : skip it.
            if (i >= len) break;
            i += 2 + d[i];
            continue;
        }
        int size = prefix & 3;if (size == 3) size = 4;
        if (i + size > len) break;
        uint32_t u = 0;
        for (int k = 0;k < size;k++) u |= (uint32_t)d[i+k] << (8*k);
        int32_t s = (size == 1) ? (int8_t)u : (size == 2) ? (int16_t)u : (int32_t)u;
        i += size;
        int type = (prefix >> 2) & 3,tag = prefix >> 4;
        uint32_t full = (size == 4) ? u : ((uint32_t)g.page << 16) | u;             // A usage, with its page.

        if (type == 1) {                                                            // Global items
            switch(tag) {
                case 0:     g.page = u;break;
                case 1:     g.min = s;break;
                case 2:     g.max = s;g.maxUnsigned = u;break;
                case 7:     g.size = u;break;
                case 8:     g.id = u;layout->usesIds = true;break;
                case 9:     g.count = u;break;
                case 10:    if (sp < 4) stack[sp++] = g;break;
                case 11:    if (sp > 0) g = stack[--sp];break;
            }
        } else if (type == 2) {                                                     // Local items
            switch(tag) {
                case 0:     if (usageCount < 16) usage[usageCount++] = full;break;
                case 1:     usageMin = full;range = true;break;
                case 2:     usageMax = full;range = true;break;
            }
        } else if (type == 0) {                                                     // Main items
            if (tag == 10) {                                                        // Collection
                depth++;
                uint32_t cu = (usageCount > 0) ? usage[0] : 0;
                if (u == 1 && padDepth < 0 &&                                       // Application : joystick, gamepad,
                    (cu == 0x10004 || cu == 0x10005 || cu == 0x10008)) {            // multi axis controller.
                    padDepth = depth;
                    layout->isGamepad = true;
                }
            } else if (tag == 12) {                                                 // End collection
                if (depth == padDepth) padDepth = -1;
                if (depth > 0) depth--;
            } else if (tag == 8) {                                                  // Input
                int32_t max = (g.min >= 0 && g.max < g.min) ? (int32_t)g.maxUnsigned : g.max;
                for (uint32_t n = 0;n < g.count;n++) {
                    bool variable = (u & 3) == 2;                                   // Data, variable (not constant, not an array)
                    if (padDepth >= 0 && variable && g.size >= 1 && g.size <= 32) {
                        uint32_t us = 0;
                        if (usageCount > 0) {
                            us = usage[(n < (uint32_t)usageCount) ? n : (uint32_t)usageCount - 1];
                        } else if (range) {
                            us = usageMin + n;
                            if (us > usageMax) us = usageMax;
                        }
                        uint8_t button = 0;
                        int kind = _HIDFieldKind(us,&button);
                        if (kind >= 0 && layout->count < HID_MAX_FIELDS) {
                            HIDFIELD *f = &layout->field[layout->count++];
                            f->reportId = g.id;f->kind = kind;f->button = button;
                            f->size = g.size;f->bit = offset[g.id];
                            f->min = g.min;f->max = max;
                        }
                    }
                    offset[g.id] += g.size;
                }
            }
            usageCount = 0;range = false;                                           // Main items end the locals.
        }
    }
    return layout->isGamepad && layout->count > 0;
}
