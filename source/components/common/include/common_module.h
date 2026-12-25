// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common_module.h
//      Purpose :   Common include files
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>

#define APIX

//
//      Where files are kept : 1 (the default) the microSD card, 0 a USB key on the board's
//      hub. It is here, rather than in the storage part, because the USB part needs it too
//      (TinyUSB's mass storage support is only built for a USB key).
//
#ifndef USESDCARD
#define USESDCARD           (1)
#endif

#ifdef DEBUG
#define LOG   COMPrint
#define ASSERT(x) if (!(x)) ERROR("Assert")
#else
#define LOG(...)    {}
#define ASSERT(x)   {}
#endif

#define ERROR(x) COMError(x,__LINE__,__FILE__)

typedef void (*COMUPDATEFUNCTION)(void);

void COMInitialise(void);
APIX void COMWrite(char *s);
void COMPrint(char *format,...);
void COMError(char *msg,int line,char *fileName);

APIX uint32_t COMClock(void);
APIX uint64_t COMClockMicroseconds(void);
APIX uint32_t COMGetFreeSystemMemory(void);
APIX void COMWait(uint32_t ms);

//
//      What each task has run for since the last call (the board ; the runtime has none).
//
typedef struct {
    char name[16];
    int core;                                                                       // 0 or 1, -1 if it can be on either
    uint32_t us;                                                                    // Microseconds
} COMTASKTIME;

int COMGetTaskTimes(COMTASKTIME *times,int max);
void COMStartProfile(int core,int us);                                              // Where a core is, each so many microseconds
int COMGetProfile(const uint32_t **where);                                          // The addresses so far (the board, 8192 at most)

bool COMAppRunning(void);
void COMAddUpdateFunction(COMUPDATEFUNCTION updateFunc);
void COMUpdate(void);
APIX char *COMPlatformName(void);
APIX int COMArgumentCount(void);                                                    // The command line (in the runtime;
APIX char *COMArgument(int n);                                                      // none on the board) : argv[1] on.
APIX void COMSerialWrite(uint8_t byte);                                             // The serial link (on the board, the
APIX int COMSerialRead(void);                                                       // USB-C port the log uses) : next byte, or -1.
APIX void COMSerialWriteBlock(const uint8_t *data,int count);                       // Bytes, waiting for room (up to a second).
APIX void COMSetLogging(bool on);                                                   // Log on or off (off : the link is in use).
APIX void COMUartSetup(int baud,int dataBits,int parity);                           // The UART (UEXT) : parity 0 none, 1 odd, 2 even
APIX bool COMUartWrite(uint8_t byte);                                               // Send : false if there is no room.
APIX int COMUartRead(void);                                                         // Next byte received, or -1.

//
//      The application's main function is MAINPROGRAM() : in the runtime, the SDL wrapper
//      calls it ; on the board, app_main() (in common.c) does.
//
#ifdef RUNTIME
bool SYSYield(void);
const char *SYSProgramDirectory(void);                                              // Where the program is, with a / at the end
bool SYSIsUnattended(void);                                                         // No window, and nothing controlling it
void SYSExit(int code);                                                             // Close the runtime, with an exit code
#define KEEPINRAM(x) x
#else
#include "esp_attr.h"
#define KEEPINRAM(x) IRAM_ATTR x
void *COMGetI2CBus(void);                                                           // The board's I2C bus (an
                                                                                    // i2c_master_bus_handle_t) : HDMI and audio.
#endif
#define MAINPROGRAM MainApplication
int MAINPROGRAM(void);

extern uint8_t commonFont[];                                                        // 5 x 7, $20-$7F, 5 bytes each (a column each)
