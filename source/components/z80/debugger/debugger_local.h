// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger_local.h
//      Purpose :   Z80 debugger internals.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

typedef struct _DebuggerState {
    bool running;                                                                   // Running, not stopped
    bool showing;                                                                   // The debugger screen is shown
    uint16_t codeAddress;                                                           // Top of the disassembly
    uint16_t dataAddress;                                                           // Start of the memory dump
    int page;                                                                       // The memory dump's page, -1 as the Z80 sees
    int breakpoint;                                                                 // The breakpoint (F9), -1 none
    int stepBreakpoint;                                                             // Where step over stops, -1 none
} DEBUGGERSTATE;

extern DEBUGGERSTATE dbg;
extern uint8_t (*dbgPeek)(uint16_t address);                                        // Read memory, no side effects
uint8_t DBGReadData(uint16_t address);                                              // For the dump : the page, or as the Z80
extern DBGINFOFUNCTION dbgInfo;                                                     // The machine's lines

//
//      The screen : a grid of characters, drawn by screen.c, shown by platform.c.
//
#define GRID_WIDTH      (42)                                                        // 40, and a blank column each side.
#define GRID_HEIGHT     (25)
#define CELL_WIDTH      (6)                                                         // Character cell, in font pixels (5 x 7 font)
#define CELL_HEIGHT     (8)

#define DBG_BACKGROUND  (0)                                                         // Colours (indices into dbgColours[])
#define DBG_ADDRESS     (1)
#define DBG_DATA        (2)
#define DBG_HIGHLIGHT   (3)
#define DBG_BREAKPOINT  (4)

typedef struct _DebuggerCell {
    uint8_t character;                                                              // $20-$7F
    uint8_t colours;                                                                // Foreground << 4 | background
} DBGCELL;

extern DBGCELL dbgGrid[GRID_HEIGHT][GRID_WIDTH];
extern uint8_t dbgRowShift[GRID_HEIGHT];                                            // Each row moved right, in font pixels.
extern const uint16_t dbgColours[5];                                                // 0xRGB, 4 bits each.
extern uint8_t debuggerFont[];                                                      // 5 x 7, $20-$7F

void DBGDrawScreen(void);                                                           // Fill the grid.

//
//      The platform (platform.c).
//
void DBGPlatformStart(void);                                                        // First call of DBGExecute()
void DBGPlatformSound(bool on);                                                     // Sound on or off (stopped)
void DBGPlatformShow(void);                                                         // Show the grid, or take it off.
