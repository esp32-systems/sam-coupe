// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      storage_module_local.h
//      Purpose :   Storage : library internals.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "ff.h"

#define CHECKFSAVAILABLE() if (!STGIsAvailable()) return FSERR_STORAGE              // Error if there is no card (key).

//
//      Whichever it is, the card or the key is FatFs drive 0, "0:", the default drive.
//
#define STG_DRIVE           "0:"
#define STG_PDRV            (0)

//
//      The microSD card : native 4 bit SDMMC (slot 0, its own pins) at 20MHz. GPIO45 low
//      powers the card ; its I/O is powered by the chip's LDO channel 4.
//
#define SD_FREQUENCY_KHZ    (20000)
#define SD_POWER_GPIO       (45)
#define SD_LDO_CHANNEL      (4)
#define SD_CLK_GPIO         (43)
#define SD_CMD_GPIO         (44)
#define SD_D0_GPIO          (39)
#define SD_D1_GPIO          (40)
#define SD_D2_GPIO          (41)
#define SD_D3_GPIO          (42)

#define USBKEY_IO_TIMEOUT   (5*1000)                                                // Give up on a key read/write after this (ms)
#define USBKEY_WAIT         (10*1000)                                               // STGInitialise() waits this long for the key.

bool STGMount(void);                                                                // Mount the card or key (sdcard.c, usbkey.c).

void STGStartLED(void);                                                             // (led.c)
void FSInitialise(void);
void FSCDInitialise(void);
bool FSProcessFileName(char **pFileName);
int32_t FSAllocateRecord(bool isDirectory);
void FSFreeRecord(int32_t handle);
char *FSCDMapCurrentName(char *name);
int32_t FSGetValidateHandle(int32_t handle, bool isDirectory,void **fsObjectPtr);
int32_t FSMapErrorCode(FRESULT res);
