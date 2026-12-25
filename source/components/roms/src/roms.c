// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      roms.c
//      Purpose :   Loads the ROMs from the storage, and waits for any that are missing.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      If any is missing the display says which, and where it goes. They are looked for again each second, so
//      the machine starts when the last is there : control.py can send them meanwhile.
//
//      On the PC, one that isn't on the storage is looked for in roms/<machine> beside the program as well, so
//      that one set does for every storage directory.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "roms_module.h"
#include "display_module.h"
#include "storage_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define SCALE           (3)                                                         // Pixel size
#define CELL_WIDTH      (6 * SCALE)
#define CELL_HEIGHT     (10 * SCALE)
#define LEFT            (80)
#define TOP             (60)
#define RETRY_MS        (1000)
#define COLOUR_PAPER    (0x222266)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFFF11)

/**
 * @brief      Get memory for one. On the board it is PSRAM : small pieces are usually internal, and would
 *             leave no room for the machine's own large ones.
 */
static uint8_t *_Allocate(uint32_t size) {
    #ifdef RUNTIME
    return malloc(size);
    #else
    return heap_caps_malloc(size,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    #endif
}

/**
 * @brief      Read one, if it is there and is the right size.
 *
 * @return     NULL, or what is wrong with it.
 */
static const char *_LoadOne(const char *machine,ROMFILE *rom) {
    char name[FS_MAXFILENAMESIZE+1];
    const char *problem = "isn't there";
    uint8_t *data = _Allocate(rom->size);
    if (data == NULL) return "doesn't fit in memory";
    snprintf(name,sizeof(name),"/roms/%s/%s",machine,rom->name);
    int32_t h = STGIsAvailable() ? FSOpenMode(name,FSMODE_READ) : -1;
    if (h >= 0) {
        const bool ok = FSSize(h) == (int32_t)rom->size && FSRead(h,data,rom->size) == (int32_t)rom->size;
        FSClose(h);
        if (ok) { rom->data = data;return NULL; }
        problem = "is the wrong size";
    }
    #ifdef RUNTIME
    char path[1024];
    snprintf(path,sizeof(path),"%sroms/%s/%s",SYSProgramDirectory(),machine,rom->name);
    FILE *f = fopen(path,"rb");
    if (f != NULL) {
        const bool ok = fread(data,1,rom->size,f) == rom->size && fgetc(f) == EOF;
        fclose(f);
        if (ok) { rom->data = data;return NULL; }
        problem = "is the wrong size";
    }
    #endif
    free(data);
    return problem;
}

static void _Print(int row,const char *text,uint32_t ink) {
    for (int x = LEFT;*text != '\0' && x + CELL_WIDTH <= DSP_WIDTH;text++,x += CELL_WIDTH) {
        const int c = (*text < 0x20 || *text > 0x7E) ? '?' : *text;
        const uint8_t *glyph = commonFont + (c - 0x20) * 5;
        for (int i = 0;i < 5 * 8;i++) {
            if (glyph[i / 8] & (1 << (i & 7))) DSPFillRect(x + i / 8 * SCALE,TOP + row * CELL_HEIGHT + (i & 7) * SCALE,SCALE,SCALE,ink);
        }
    }
}

/**
 * @brief      Load them all. Any that are missing are waited for.
 *
 * @param[in]  machine  Their directory in /roms
 * @param      roms     Which. Their data is filled in
 * @param[in]  idle     Called while it waits
 *
 * @return     false if it was closed, or nobody can put them there (the PC, with -headless and no -control).
 */
bool ROMLoad(const char *machine,ROMFILE *roms,void (*idle)(void)) {
    char line[160];
    int lastMissing = 0;
    while (COMAppRunning()) {
        const char *problems[32];
        int missing = 0,row = 2;
        for (int i = 0;roms[i].name != NULL;i++) {
            problems[i] = (roms[i].data == NULL) ? _LoadOne(machine,&roms[i]) : NULL;
            if (problems[i] != NULL && roms[i].isOptional) problems[i] = NULL;
            if (problems[i] != NULL) missing++;
        }
        if (missing == 0) {
            if (lastMissing != 0) { DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT); }
            return true;
        }
        if (missing != lastMissing) {
            DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,COLOUR_PAPER);
            snprintf(line,sizeof(line),"ROMs are needed, in /roms/%s on the SD card :",machine);
            _Print(0,line,COLOUR_TITLE);LOG("%s",line);
            for (int i = 0;roms[i].name != NULL;i++) {
                if (problems[i] == NULL) continue;
                snprintf(line,sizeof(line),"%s %s",roms[i].name,problems[i]);
                _Print(row++,line,COLOUR_INK);LOG("    %s",line);
            }
            _Print(row + 1,"documents/roms.md says where to get them.",COLOUR_INK);
            _Print(row + 2,"It starts when they are all there.",COLOUR_INK);
            DSPFlush(0,DSP_HEIGHT);
            lastMissing = missing;
        }
        #ifdef RUNTIME
        if (SYSIsUnattended()) return false;
        #endif
        const uint32_t start = COMClock();
        while (COMAppRunning() && COMClock() - start < RETRY_MS) { idle();COMUpdate(); }
    }
    return false;
}

void ROMFree(ROMFILE *rom) { free(rom->data);rom->data = NULL; }
