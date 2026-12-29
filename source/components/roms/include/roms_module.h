// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      roms_module.h
//      Purpose :   The ROMs : files on the storage, one for each.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"
#include <stdint.h>

//
//      The ROMs aren't built in. Each is a file, as it was downloaded, in /systems/roms/<machine> on the SD card.
//      documents/roms.md says what they are, and where to get them.
//
typedef struct {
    const char *name;                                                               // The file. NULL ends the list
    uint32_t size;                                                                  // What it has to be
    bool isOptional;                                                                // It can do without. Its data is then NULL
    uint8_t *data;                                                                  // It, once it is loaded
} ROMFILE;

bool ROMLoad(const char *machine,ROMFILE *roms,void (*idle)(void));                 // Wait for them all. false : there is no hope of it
void ROMFree(ROMFILE *rom);                                                         // (Its data has been copied.)
