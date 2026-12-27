// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sam_machine.c
//      Purpose :   Memory, the ASIC, and running a frame
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The Z80 is built in here, with its memory and ports.
//
//      Memory : four pages of 16K, of the 32 (16 in a 256K SAM). LMPR has the first two, which follow each other, and HMPR the
//      others. The two halves of the ROM can be over the first and the last.
//
//      The ASIC has the memory first. RAM waits for a time that is a multiple of 8 T-states while the picture is drawn, and of 4
//      the rest of the time. In mode 1 that is 8 in every other 64 T-states too. ROM never waits. The ASIC's own ports wait for 8.
//
//      A line is run in pieces, so each has only one of those. The picture's part of a line is its last 256 T-states of 384. The
//      border to the right of it is in the first of the next line.
//

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "common_module.h"
#include "sam_module.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define INT_LENGTH      (128)                                                       // T-states
#define INT_LINE        (0x01)
#define INT_FRAME       (0x08)
#define NO_INTERRUPT    (0x1F)
#define LMPR_RAM0       (0x20)                                                      // No ROM in the first page
#define LMPR_ROM1       (0x40)                                                      // The ROM's second half in the last
#define LMPR_PROTECT    (0x80)                                                      // The first page can't be written
#define HMPR_EXTERNAL   (0x80)                                                      // The last two are the external memory, which there isn't.
#define BORDER_OFF      (0x80)                                                      // No picture, in modes 3 and 4
#define BORDER_BEEPER   (0x10)
#define TAIL            (32)                                                        // Of the right border, in the next line
#define LEFT_START      (96)                                                        // The left border, that is shown,
#define PICTURE_START   (128)                                                       // and the picture
#define TOP_BORDER      ((SAM_SHOWN - SAM_PICTURE) / 2)
#define TURBO_MOST      (32)

SAMSTATE sam;
static ROMFILE *roms = NULL;
static int nextROM = ROM_30,nextMemory = 512;
static uint8_t *readPage[4],*writePage[4];                                          // Where each is
static uint8_t *nothing,*nowhere;                                                   // Reads as $FF ; writes are lost
static uint32_t waits[4];                                                           // 7, 3 or 0 : each page's, now
static bool isRAM[4];
static uint32_t waitMask = 3;                                                       // RAM's, now
static uint32_t base = 0;                                                           // The time that the Z80 was started at, in the line
static int lineNow = 0,rate = 1;                                                    // rate : the Z80's T-states in each, with turbo
static bool turbo = false;
static int turboRate = 1;
static int64_t lineStart = 0;                                                       // T-states, at the start of this line
static SAMLINE job;                                                                 // The line being drawn
static bool isDrawing = false,isJob = false;

// *******************************************************************************************
//
//                                          Memory
//
// *******************************************************************************************

static inline uint8_t *_RAM(int page) { return sam.ram + (page & (SAM_PAGES - 1)) * SAM_PAGE; }

static void KEEPINRAM(_SetWaits)(uint32_t mask) {
    waitMask = (rate == 1) ? mask : 0;
    for (int i = 0;i < 4;i++) waits[i] = isRAM[i] ? waitMask : 0;
}

static void KEEPINRAM(_MapPage)(int n,int page,const uint8_t *rom,bool canWrite) {
    page &= SAM_PAGES - 1;
    uint8_t *ram = (page < sam.pages) ? _RAM(page) : NULL;
    readPage[n] = (rom != NULL) ? (uint8_t *)rom : (ram != NULL) ? ram : nothing;
    writePage[n] = (rom != NULL || ram == NULL || !canWrite) ? nowhere : ram;
    isRAM[n] = rom == NULL;
    waits[n] = isRAM[n] ? waitMask : 0;
}

static void KEEPINRAM(_Map)(void) {
    const bool isExternal = (sam.hmpr & HMPR_EXTERNAL) != 0;
    _MapPage(0,sam.lmpr,(sam.lmpr & LMPR_RAM0) ? NULL : sam.rom,(sam.lmpr & LMPR_PROTECT) == 0);
    _MapPage(1,sam.lmpr + 1,NULL,true);
    _MapPage(2,sam.hmpr,isExternal ? nothing : NULL,true);
    _MapPage(3,sam.hmpr + 1,(sam.lmpr & LMPR_ROM1) ? sam.rom + SAM_PAGE : isExternal ? nothing : NULL,true);
}

uint8_t SAMPeek(uint16_t address) { return readPage[address >> 14][address & (SAM_PAGE - 1)]; }
void SAMPoke(uint16_t address,uint8_t data) {
    const int page = (address >= 0x8000) ? sam.hmpr + ((address >> 14) & 1) : sam.lmpr + (address >> 14);
    _RAM(page)[address & (SAM_PAGE - 1)] = data;
}

// *******************************************************************************************
//
//                                        The picture
//
// *******************************************************************************************

static inline int _Mode(void) { return (sam.vmpr >> 5) & 3; }
static inline bool _IsOff(void) { return _Mode() >= 2 && (sam.border & BORDER_OFF); }
static inline uint8_t _BorderColour(void) { return ((sam.border >> 2) & 8) | (sam.border & 7); }

/**
 * @brief      The left border that is shown begins : a line for the display.
 */
static void KEEPINRAM(_BeginJob)(void) {
    const int shown = lineNow - (SAM_FIRST_LINE - TOP_BORDER);
    isJob = isDrawing && shown >= 0 && shown < SAM_SHOWN;
    if (!isJob) return;
    job.line = shown;job.isPicture = false;job.mode = 0;job.high = 0;job.changes = 0;
    job.border = _IsOff() ? 0xFF : _BorderColour();
    memcpy(job.clut,sam.clut,16);
}

/**
 * @brief      What the ASIC reads in this line. (All at once : a program that changes it as it is drawn isn't followed.)
 */
static void KEEPINRAM(_Fetch)(void) {
    const int y = lineNow - SAM_FIRST_LINE,mode = _Mode();
    if (!isJob || y < 0 || y >= SAM_PICTURE || _IsOff()) return;
    job.isPicture = true;job.mode = mode;job.high = (mode == 2) ? (sam.hmpr >> 3) & 12 : 0;
    const uint8_t *p = _RAM((mode >= 2) ? sam.vmpr & 0x1E : sam.vmpr & 0x1F);
    if (mode >= 2) { memcpy(job.data,p + y * 128,128);return; }
    memcpy(job.data,p + ((mode == 1) ? y * 32 : ((y & 0xC0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2)),32);
    memcpy(job.data + 32,p + ((mode == 1) ? 0x2000 + y * 32 : 0x1800 + (y >> 3) * 32),32);
}

static void KEEPINRAM(_EndJob)(void) { if (isJob) VIDLine(&job);isJob = false; }

/**
 * @brief      The border or a colour is changed now. t is the time in this line.
 */
static void KEEPINRAM(_Change)(uint8_t what,uint8_t value,int t) {
    const int cell = (t < LEFT_START) ? SAM_CELLS - SAM_LEFT_CELLS + t / 8 : (t - LEFT_START) / 8;
    if (isJob && job.changes < SAM_CHANGES && cell < SAM_CELLS) job.change[job.changes++] = (SAMCHANGE){ cell,what,value };
}

/**
 * @brief      What the ASIC read last, of the attributes : the third byte of each four in modes 3 and 4.
 */
static uint8_t _Attribute(int t) {
    const int y = lineNow - SAM_FIRST_LINE,x = (t - PICTURE_START) / 8,mode = _Mode();
    if (y < 0 || y >= SAM_PICTURE || x < 0 || x >= 32 || _IsOff()) return 0xFF;
    const uint8_t *p = _RAM((mode >= 2) ? sam.vmpr & 0x1E : sam.vmpr & 0x1F);
    if (mode >= 2) return p[y * 128 + x * 4 + 2];
    return p[((mode == 1) ? 0x2000 + y * 32 : 0x1800 + (y >> 3) * 32) + x];
}

// *******************************************************************************************
//
//                                         The ports
//
// *******************************************************************************************

static inline int KEEPINRAM(_Time)(void) { return (int)base + ((rate == 1) ? z80.elapsed : z80.elapsed / rate); } // In the line
int64_t KEEPINRAM(SAMNow)(void) { return lineStart + _Time(); }
int64_t SAMClock(void) { return lineStart; }
int SAMLineNow(void) { return lineNow; }

static uint8_t KEEPINRAM(_In)(uint16_t port) {
    const uint8_t low = port,high = port >> 8;
    switch(low) {
        case 0xF8: {
            const int t = _Time(),y = lineNow - SAM_FIRST_LINE;
            if (high & 1) return (y >= 0 && y < SAM_PICTURE) ? y : SAM_PICTURE;
            return ((t >= PICTURE_START) ? (t - PICTURE_START) & 0xFC : 0) | (sam.border & 1);
        }
        case 0xF9:      return (KEYRead(high,SAMNow()) & 0xE0) | sam.status;
        case 0xFA:      return sam.lmpr;
        case 0xFB:      return sam.hmpr;
        case 0xFC:      return sam.vmpr;
        case 0xFE:      return (KEYRead(high,SAMNow()) & 0x1F) | 0xA0;
        case 0xFF:      return _Attribute(_Time());
    }
    if ((low & 0xE8) == 0xE0) return DSKRead((low >> 4) & 1,low & 7,SAMNow());
    return 0xFF;
}

static void KEEPINRAM(_Out)(uint16_t port,uint8_t data) {
    const uint8_t low = port,high = port >> 8;
    switch(low) {
        case 0xF8:
            data &= 0x7F;
            if (sam.clut[high & 15] != data) { sam.clut[high & 15] = data;_Change(high & 15,data,_Time()); }
            return;
        case 0xF9:      sam.line = data;return;
        case 0xFA:      if (data != sam.lmpr) { sam.lmpr = data;_Map(); }return;
        case 0xFB:      if (data != sam.hmpr) { sam.hmpr = data;_Map(); }return;
        case 0xFC:      sam.vmpr = data & 0x7F;return;
        case 0xFE: {
            const uint8_t was = _IsOff() ? 0xFF : _BorderColour(),old = sam.border;
            sam.border = data;
            const uint8_t now = _IsOff() ? 0xFF : _BorderColour();
            if (now != was) _Change(CHANGE_BORDER,now,_Time());
            if ((old ^ data) & BORDER_BEEPER) AUDWrite(SOUND_BEEPER,(data & BORDER_BEEPER) ? 1 : 0,SAMNow());
            return;
        }
        case 0xFF: {
            static uint8_t chosen = 0;
            if (high & 1) chosen = data & 31; else AUDWrite(chosen,data,SAMNow());
            return;
        }
    }
    if ((low & 0xE8) == 0xE0) DSKWrite((low >> 4) & 1,low & 7,data,SAMNow());
}

// *******************************************************************************************
//
//                                          The Z80
//
// *******************************************************************************************

#define PAGE_OF(a)          ((uint16_t)(a) >> 14)
#define Z80_READ(a)         (readPage[PAGE_OF(a)][(a) & (SAM_PAGE - 1)])
#define Z80_FETCH(a)        Z80_READ(a)
#define Z80_M1(a)           Z80_READ(a)
#define Z80_WRITE(a,d)      (writePage[PAGE_OF(a)][(a) & (SAM_PAGE - 1)] = (d))
#define Z80_IN(p)           _In(p)
#define Z80_OUT(p,d)        _Out(p,d)
#define Z80_NEXTREG(r,d)    ((void)(d))                                             // (There is none.)
#define Z80_RETN()          { }
#define Z80_RETI()          { }
#define Z80_IM()            { }
#define Z80_ACKNOWLEDGE()   (0xFF)                                                  // Nothing drives the bus
#define Z80_TRAPS           (0)
#define Z80_PAGES(p)        (readPage[p] - (p) * SAM_PAGE)
#define Z80_PAGE_SHIFT      (14)
#define Z80_CONTEND(time,a) (waits[PAGE_OF(a)] & ~(base + (uint32_t)(time) + 1))    // To the next multiple of 8 (or 4), less 1
#define Z80_CODE_WAIT(pc)   (waits[PAGE_OF(pc)])
#define Z80_CONTEND_CODE(time,kept) ((kept) & ~(base + (uint32_t)(time) + 1))
#define Z80_CONTEND_PORT(time,p) ((((p) & 0xF8) == 0xF8 && rate == 1) ? (6 - (base + (uint32_t)(time))) & 7 : 0)
#include "z80_execute.h"

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }

static void _DebugInfo(int line,char *buffer) {
    if (line == 0) sprintf(buffer,"LM\t%02X\tHM\t%02X",sam.lmpr,sam.hmpr);
    if (line == 1) sprintf(buffer,"VM\t%02X\tLN\t%d",sam.vmpr,lineNow);
}
static void _DebugReset(void) { SAMPressReset(); }
static uint8_t _DebugPage(int page,uint16_t offset) { return _RAM(page)[offset]; }
#endif

// *******************************************************************************************
//
//                                    Reset, and a frame
//
// *******************************************************************************************

static uint8_t *_Allocate(int size,bool isFast) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | (isFast ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM));
    #endif
}

bool SAMInitialise(void) {
    sam.ram = _Allocate(SAM_PAGES * SAM_PAGE,false);
    nothing = _Allocate(SAM_PAGE,false);nowhere = _Allocate(SAM_PAGE,false);
    if (sam.ram == NULL || nothing == NULL || nowhere == NULL) return false;
    memset(nothing,0xFF,SAM_PAGE);
    sam.pages = SAM_PAGES;
    #ifdef CPU_DEBUGGER
    DBGSetMachine(SAMPeek,_DebugInfo,_DebugReset);
    DBGSetPages(_DebugPage,SAM_PAGES,0);
    #endif
    return VIDInitialise();
}

static const char *versions[SAM_ROMS] = { "3.0","3.1","2.5","2.1","1.0" };
void SAMSetROMs(ROMFILE *files) { roms = files; }
const char *SAMROMName(int rom) { return versions[rom]; }
bool SAMHasROM(int rom) { return roms != NULL && roms[rom].data != NULL; }
int SAMGetROM(void) { return nextROM; }
void SAMSetROM(int rom) { if (rom >= 0 && rom < SAM_ROMS) nextROM = rom; }
const char *SAMMissingROMs(void) { return SAMHasROM(nextROM) ? "" : roms[nextROM].name; }
int SAMGetMemory(void) { return nextMemory; }
void SAMSetMemory(int k) { nextMemory = (k == 256) ? 256 : 512; }

void SAMPressReset(void) {
    sam.lmpr = sam.hmpr = sam.vmpr = 0;
    sam.line = 0xFF;sam.status = NO_INTERRUPT;
    _Out(0xFE,0);
    AUDReset(SAMNow());
    _Map();
    Z80Reset();
    Z80SetIRQ(false);
}

void SAMReset(void) {
    sam.pages = (nextMemory == 256) ? 16 : 32;
    sam.rom = roms[nextROM].data;
    memset(sam.ram,0,SAM_PAGES * SAM_PAGE);
    memset(sam.clut,0,16);
    DSKReset();
    SAMPressReset();
    VIDRedraw();
}

void SAMPressBreak(void) { Z80NMI(); }

void SAMSetTurbo(bool on) { turbo = on;turboRate = 1; }
bool SAMGetTurbo(void) { return turbo; }

/**
 * @brief      After a frame : change turbo's speed for what is left of the time.
 *
 * @param[in]  taken  Microseconds that the frame took
 * @param[in]  most   What it can take
 */
void SAMAdjustTurbo(int taken,int most) {
    if (!turbo || taken <= 0) return;
    int better = turboRate * most / taken;
    if (better > turboRate + 1) better = turboRate + 1;                             // Slowly up, but straight down.
    turboRate = (better < 1) ? 1 : (better > TURBO_MOST) ? TURBO_MOST : better;
}

/**
 * @brief      Run the Z80 until a time in this line. It can go a little past.
 */
static void KEEPINRAM(_RunTo)(int t,uint32_t mask) {
    if ((int)base >= t) return;
    _SetWaits(mask);
    const int ran = Z80Execute((t - (int)base) * rate);
    base += (rate == 1) ? ran : (ran + rate - 1) / rate;
    z80.elapsed = 0;
}

static void KEEPINRAM(_Interrupt)(uint8_t which) { sam.status &= ~which;Z80SetIRQ(true); }

static void KEEPINRAM(_RunLine)(void) {
    const int y = lineNow - SAM_FIRST_LINE;
    if (lineNow == 0) _Interrupt(INT_FRAME);
    if (sam.line < SAM_PICTURE && sam.line == y) _Interrupt(INT_LINE);
    const uint32_t first = (_Mode() == 0) ? 7 : 3;                                  // Mode 1's
    _RunTo(TAIL,first);
    _EndJob();
    _RunTo(64,first);
    _RunTo(LEFT_START,3);
    _BeginJob();
    _RunTo(PICTURE_START,3);
    if (sam.status != NO_INTERRUPT) { sam.status = NO_INTERRUPT;Z80SetIRQ(false); }
    _Fetch();
    if (y >= 0 && y < SAM_PICTURE && !_IsOff()) _RunTo(SAM_LINE,7);
    else if (_Mode() != 0) _RunTo(SAM_LINE,3);
    else for (int t = PICTURE_START;t < SAM_LINE;t += 64) _RunTo(t + 64,((t >> 6) & 1) ? 3 : 7);
    base -= SAM_LINE;
    lineStart += SAM_LINE;
    AUDAdvance(lineStart);
}

void KEEPINRAM(SAMRunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    const uint64_t before = z80.totalCycles;
    isDrawing = draw;
    rate = turbo ? turboRate : 1;
    KEYUpdate();DSKUpdate();
    for (lineNow = 0;lineNow < SAM_LINES;lineNow++) {
        _RunLine();
        #ifdef CPU_DEBUGGER
        if (!COMAppRunning()) break;
        #endif
    }
    SAMGetStatistics()->cycles += z80.totalCycles - before;
}
