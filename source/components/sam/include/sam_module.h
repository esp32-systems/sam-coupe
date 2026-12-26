// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sam_module.h
//      Purpose :   The SAM Coupe : a Z80 at 6MHz, its ASIC, an SAA1099 and two WD1772s
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "z80_module.h"
#include "wd1793_module.h"
#include "roms_module.h"

#define SAM_CLOCK       (6000000)                                                   // T-states a second
#define SAM_LINE        (384)                                                       // T-states
#define SAM_LINES       (312)
#define SAM_FIRST_LINE  (68)                                                        // The picture's. The frame's interrupt is at line 0
#define SAM_PICTURE     (192)
#define SAM_FRAME       (SAM_LINE * SAM_LINES)
#define SAM_FRAME_US    (SAM_FRAME / 6)
#define SAM_PAGE        (0x4000)
#define SAM_PAGES       (32)
#define SAM_WIDTH       (320)                                                       // What is shown : 256 x 192, and some of the border
#define SAM_SHOWN       (240)
#define SAM_DRIVES      (2)
#define SAM_MAX_SPEED   (16)
#define SAM_COLOURS     (128)

typedef enum { ROM_30,ROM_31,ROM_25,ROM_21,ROM_10,SAM_ROMS } SAMROM;                // In the order that SAMSetROMs() has them

typedef struct {
    uint8_t lmpr,hmpr,vmpr,border,line;                                             // The ASIC's registers
    uint8_t clut[16];
    uint8_t status;                                                                 // Bits 0-4 : which interrupts there are, active low
    uint8_t *ram;                                                                   // 512K
    int pages;                                                                      // That it has : 16 or 32
    const uint8_t *rom;                                                             // 32K
    FDC fdc[SAM_DRIVES];                                                            // Each drive has its own.
} SAMSTATE;

extern SAMSTATE sam;

//
//      A line to be drawn. It is 40 cells of 8 T-states : 4 of the border, the picture's 32, and 4 of the border. What the program
//      changes meanwhile is in change[].
//
#define SAM_CELLS       (40)
#define SAM_LEFT_CELLS  (4)
#define SAM_CHANGES     (48)
enum { CHANGE_BORDER = 16 };                                                        // Less than that is one of the CLUT.
typedef struct { uint8_t cell,what,value; } SAMCHANGE;

typedef struct {
    uint8_t line,isPicture,mode,border,high,changes;                                // high : mode 3's colours, bits 2 and 3
    uint8_t spare[2];                                                               // So that the rest are words
    uint8_t clut[16];
    uint8_t data[128];                                                              // Modes 1 and 2 : 32 of pixels, 32 of attributes
    SAMCHANGE change[SAM_CHANGES];                                                  // Last, as only those used are compared.
} __attribute__((aligned(4))) SAMLINE;

typedef struct {
    uint64_t cycles,busy;                                                           // T-states, and microseconds
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, microseconds. -1 : not kept
} SAMSTATISTICS;

//      sam_machine.c
bool SAMInitialise(void);                                                           // false if there isn't enough memory
void SAMSetROMs(ROMFILE *roms);                                                     // In SAMROM's order, before SAMReset()
const char *SAMMissingROMs(void);                                                   // What it can't start without, or ""
const char *SAMROMName(int rom);                                                    // Its version
bool SAMHasROM(int rom);
void SAMSetROM(int rom);                                                            // From the next reset
int SAMGetROM(void);
void SAMSetMemory(int k);                                                           // 256 or 512, from the next reset
int SAMGetMemory(void);
void SAMReset(void);                                                                // Turn it off, and on
void SAMPressReset(void);                                                           // The button : memory is kept
void SAMPressBreak(void);                                                           // The other button : NMI
void SAMSetTurbo(bool on);                                                          // The Z80 has all the time there is
bool SAMGetTurbo(void);
void SAMAdjustTurbo(int taken,int most);                                            // After a frame, microseconds
void SAMRunFrame(bool draw);
int64_t SAMClock(void);                                                             // T-states since the start
int64_t SAMNow(void);                                                               // and in the middle of an instruction
int SAMLineNow(void);
uint8_t SAMPeek(uint16_t address);                                                  // As the Z80 sees it
void SAMPoke(uint16_t address,uint8_t data);                                        // RAM, whatever is over it
//      sam_run.c
bool SAMUpdate(void);                                                               // Run a frame, if it is time for one
void SAMSetSpeed(int times);                                                        // 0 is flat out
int SAMGetSpeed(void);
void SAMPause(bool on);
bool SAMIsPaused(void);
void SAMRunFrames(uint32_t frames);                                                 // Then pause
uint32_t SAMFramesLeft(void);
void SAMDrawNextFrame(void);
SAMSTATISTICS *SAMGetStatistics(void);
//      sam_video.c
bool VIDInitialise(void);
bool VIDReady(void);                                                                // The last frame has all been drawn
void VIDFlush(void);                                                                // Wait until it has
void VIDRedraw(void);                                                               // All of the next
void VIDLine(const SAMLINE *l);
void VIDFrame(void);                                                                // One has ended
//      sam_sound.c
#define SOUND_BEEPER    (32)                                                        // Less than that is one of the SAA1099's registers.
bool AUDInitialise(int sampleRate);
void AUDWrite(int reg,uint8_t data,int64_t now);
void AUDAdvance(int64_t now);
void AUDFill(int16_t *stereo,int frames);
void AUDReset(int64_t now);
//      sam_disk.c
bool DSKInsert(int drive,const char *name);                                         // On the storage, or "" for none
bool DSKInsertData(int drive,const char *name,const uint8_t *data,int size);        // Or one that has been read
bool DSKCreate(const char *name);                                                   // Make an empty one's file
const char *DSKWhere(int drive);
bool DSKIsBusy(void);
void DSKReset(void);
void DSKSave(void);                                                                 // What was written
void DSKUpdate(void);                                                               // Each frame : saves it, when it is quiet
uint8_t DSKRead(int drive,int reg,int64_t now);                                     // reg : bits 0-1 the WD1772's, 2 the side
void DSKWrite(int drive,int reg,uint8_t data,int64_t now);
//      sam_keyboard.c
enum { JOY_LEFT = 1,JOY_RIGHT = 2,JOY_UP = 4,JOY_DOWN = 8,JOY_BUTTON = 16 };
#define KEY_BOOT        '\x01'                                                      // In KEYType() : F9
void KEYUpdate(void);                                                               // Once a frame
void KEYType(const char *text);
bool KEYIsTyping(void);
void KEYSetJoystick(int n,uint8_t bits);                                            // From a gamepad : JOY_xxx
void KEYHoldJoystick(int n,uint8_t bits);                                           // From control.py
void KEYSetMouse(bool isIn);
bool KEYGetMouse(void);
uint8_t KEYRead(uint8_t high,int64_t now);                                          // The eight keys, for what the high byte of the port has low
