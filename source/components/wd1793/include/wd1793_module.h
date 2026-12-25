// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      wd1793_module.h
//      Purpose :   WD1793, WD1770 or WD1772 : the disk controller, with four drives.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define FDC_DRIVES      (4)
#define FDC_MOST_TRACKS (90)

typedef struct {                                                                    // A disk : NULL data for none
    uint8_t *data;                                                                  // All that is on each track : side 0's, then side 1's
    int tracks,sides,trackSize;
    bool isProtected;
    bool isSingle;                                                                  // Single density : a byte takes twice as long
    bool isChanged[2][FDC_MOST_TRACKS];                                             // Written to, by side and track
} FDCDISK;

typedef struct {
    FDCDISK disk[FDC_DRIVES];
    bool isSingle;                                                                  // What the machine has asked for
    bool is1770;                                                                    // Set it before FDCReset(), which leaves it
    bool is1772;                                                                    // As well as is1770 : its steps are 6, 12, 2 or 3ms
    bool is2797;                                                                    // The side is in the command. Set it as is1770
    int drive,side;                                                                 // Which is selected
    int head[FDC_DRIVES];                                                           // The track each is at
    uint8_t status,command,track,sector,data;
    bool interrupt,request;                                                         // INTRQ and DRQ
    int stage,direction,steps;                                                      // Where the command has got to
    uint8_t *bytes;                                                                 // The track it is on,
    int at,left,late;                                                               // where in it, how many bytes are left, and how often the CPU wasn't ready
    uint16_t crc;
    int64_t next,used;                                                              // Next to do something, and last did
} FDC;

void FDCReset(FDC *f);
uint8_t FDCRead(FDC *f,int reg,int64_t now);                                        // 0 status, 1 track, 2 sector, 3 data
void FDCWrite(FDC *f,int reg,uint8_t d,int64_t now);
int64_t FDCNext(const FDC *f);
void FDCRun(FDC *f,int64_t now);                                                    // now is in microseconds
bool FDCIsBusy(const FDC *f);
