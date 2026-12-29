// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      z80_debugger.h
//      Purpose :   Z80 debugger, on the board and in the runtime.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined. The machine's Z80Execute() calls
//      DBGExecute(), which runs Z80ExecuteInstructions() at full speed, with the
//      breakpoints in z80.breakAddress[] : the Z80 stops before running one. Scroll Lock
//      stops it and shows the debugger's screen ; the runtime's -debug option starts it stopped.
//      See documents/components/z80.md.
//
//      The screen is drawn in the middle of the display's frame buffer, over what is there,
//      which is put back when it goes. While it shows, the machine should not draw
//      (DBGIsShowing()).
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef void (*DBGINFOFUNCTION)(int line,char *buffer);                             // "NAME\tVALUE\tNAME\tVALUE", 0-3

void DBGSetMachine(uint8_t (*peek)(uint16_t address),DBGINFOFUNCTION info,void (*reset)(void));
void DBGSetPages(uint8_t (*read)(int page,uint16_t offset),int pages,int first);     // Memory the Z80 may not see (F3)
void DBGSetIdle(void (*function)(void));                                            // Called all the time while stopped
void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
int DBGExecute(int cycles);                                                         // Z80Execute(), under the debugger
void DBGNewFrame(void);                                                             // The machine : a frame begins (CY counts from it)
bool DBGIsShowing(void);                                                            // The debugger's screen is on the display.
void DBGKeyPressed(uint8_t code);                                                   // For every key, as it goes down, that isn't the menu's
bool DBGIsStopped(void);
int DBGStepOverAddress(uint16_t address);                                           // After a CALL/RST/block there, else -1.
