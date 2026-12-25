// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hid_module_local.h
//      Purpose :   Mouse and gamepad, internal
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
 
#pragma once

#define HID_MAX_FIELDS      (32)                                                    // Fields kept from a report descriptor.

enum { HF_X,HF_Y,HF_HAT,HF_UP,HF_DOWN,HF_RIGHT,HF_LEFT,HF_BUTTON,                   // Kinds of field.
       HF_Z,HF_RX,HF_RY,HF_RZ,HF_BRAKE,HF_ACCELERATOR,HF_KINDS };

typedef struct _HIDField {                                                          // A field in an input report.
    uint8_t     reportId;                                                           // Its report (0 : the device has no IDs)
    uint8_t     kind;                                                               // HF_xxx
    uint8_t     button;                                                             // Button number (1-16) for HF_BUTTON
    uint8_t     size;                                                               // Size in bits
    uint16_t    bit;                                                                // Bit offset in the report (after the ID)
    int32_t     min,max;                                                            // Logical range
} HIDFIELD;

typedef struct _HIDLayout {                                                         // The fields of a gamepad's reports.
    bool        isGamepad;                                                          // In a joystick/gamepad collection
    bool        usesIds;                                                            // Reports start with an ID byte
    uint8_t     count;
    HIDFIELD    field[HID_MAX_FIELDS];
} HIDLAYOUT;

typedef void (*HIDPADDRIVER)(USBREPORT *r,HIDGAMEPAD *pad);                         // A driver for a pad that needs one.

typedef struct _HIDQuirk {                                                          // Pads that need help, by VID:PID.
    uint16_t        vid,pid;
    uint8_t         a,b,x,y;                                                        // Button numbers for A B X Y (0 : default)
    HIDPADDRIVER    driver;                                                         // Its own driver (NULL : the descriptor)
    bool            sticksZ;                                                        // Z and Rz are the right stick, though it has Rx, Ry
} HIDQUIRK;

bool HIDParseDescriptor(const uint8_t *d,int len,HIDLAYOUT *layout);
void HIDProcessMouseReport(USBREPORT *r);
void HIDProcessGenericReport(USBREPORT *r);
void HIDMouseInitialise(void);
void HIDGamepadInitialise(void);

//
//      Drivers for pads that need one.
//
void HIDGeneric_081f_e401(USBREPORT *r,HIDGAMEPAD *pad);
