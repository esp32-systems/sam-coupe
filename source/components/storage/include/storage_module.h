// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      storage_module.h
//      Purpose :   Storage : files and directories on the microSD card (or a USB key, if
//                  USESDCARD is 0 : see common_module.h).
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

void STGInitialise(void);                                                           // Start the storage (and the USB, for a key).
APIX bool STGIsAvailable(void);                                                     // True if the card (or key) is mounted.
void STGLoading(void);                                                              // Something is loading : flash the board's LED

//
//      Where every system's ROMs, and the disks that it starts from, are on the SD card : a directory for each, by its
//      name on GitHub. This is the only place that says so. (/systems/binaries has the launcher's programs.)
//
#define STG_ROMS            "/systems/roms/"

#define FS_MAXFILENAMESIZE (128)                                                    // Max size of a filename

typedef struct _fsobjectInfo {                                                      // Structure to return dictionary search object
    bool isDirectory;
    uint32_t size;
    uint16_t date,time;                                                             // When it was changed, as FAT has it (hardware.md)
    bool isHidden;                                                                  // Hidden, or a system file
    bool isProtected;                                                               // Read only
    char name[FS_MAXFILENAMESIZE+1];
} FSOBJECTINFO;

APIX int32_t FSCreate(char *fileName);                                              // File & Directory prototypes.
APIX int32_t FSDelete(char *fileName);
APIX int32_t FSRename(char *oldName,char *newName);
APIX int32_t FSCreateDirectory(char *dirName);
APIX int32_t FSDeleteDirectory(char *dirName);
APIX int32_t FSChangeDirectory(char *newDir);
APIX char *FSGetCurrentDirectory(void);

APIX int32_t FSOpenDirectory(char *dirName);
APIX int32_t FSReadDirectory(int32_t handle,FSOBJECTINFO *fso);
APIX int32_t FSCloseDirectory(int32_t handle);

APIX int32_t FSOpen(char *fileName);
APIX int32_t FSRead(int32_t handle,void *data,uint32_t size);
APIX int32_t FSWrite(int32_t handle,void *data,uint32_t size);
APIX int32_t FSSeek(int32_t handle,uint32_t position);
APIX int32_t FSTell(int32_t handle);
APIX int32_t FSClose(int32_t handle);

//
//      Added for the Aquarius+ emulator's ESP32, which says more about what went wrong. FSOpen() is
//      FSOpenMode() to read and write.
//
#define FSMODE_READ         (0x01)
#define FSMODE_WRITE        (0x02)
#define FSMODE_CREATE       (0x04)                                                  // Empty it, or make it if it isn't there.
#define FSMODE_NEW          (0x08)                                                  // Make it : it must not be there.
#define FSMODE_APPEND       (0x10)                                                  // Start at the end, making it if it isn't there.

#define FS_SHORTNAMESIZE    (12)                                                    // 8.3

APIX int32_t FSOpenMode(char *fileName,int mode);
APIX int32_t FSSize(int32_t handle);
APIX int32_t FSSync(int32_t handle);                                                // Everything written is really on the card
APIX int32_t FSFastSeek(int32_t handle);                                            // It's big, and won't change size : seek quickly
APIX int32_t FSStatus(char *fileName,FSOBJECTINFO *fso);                            // (Not for the root directory)
APIX int32_t FSRemove(char *fileName);                                              // A file, or an empty directory
APIX int32_t FSGetShortName(char *fileName,char *shortName);                        // Its 8.3 name
APIX int32_t FSProtect(char *fileName,bool on);                                     // Make it read only, or not
APIX uint32_t FSFreeSpace(void);                                                    // In K. 0 if it isn't known

#define FSERR_BADNAME       (-1)                                                    // Bad file name.
#define FSERR_SYSTEM        (-2)                                                    // System error.
#define FSERR_EXIST         (-3)                                                    // File/Path/Directory bad
#define FSERR_PROTECTED     (-4)                                                    // File or Volume locked/read only.
#define FSERR_BADHANDLE     (-5)                                                    // Bad Handle (out of range/ not open)
#define FSERR_TYPE          (-6)                                                    // File handle on Directory func or vice versa.
#define FSERR_EOF           (-7)                                                    // End of Read Directory/File
#define FSERR_STORAGE       (-8)                                                    // No storage available.
#define FSERR_FOUND         (-9)                                                    // It is there already.
#define FSERR_DENIED        (-10)                                                   // Not allowed : a directory isn't empty, or a file is one.
#define FSERR_TOOMANY       (-11)                                                   // Too many open
