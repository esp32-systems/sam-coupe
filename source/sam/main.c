// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   CoCo and Dragon emulator
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Options, on the PC :
//
//          -load <file>        A disk (from the PC, not the storage), and start it
//          -1 -2 <path>        A disk on the storage, in drive 1 or 2
//          -rom <version>      3.0, 3.1, 2.5, 2.1 or 1.0
//          -memory <k>         256 or 512
//          -turbo              The Z80 as fast as it will go
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -dump <file>        Save the RAM when it closes
//          -samples <file>     Save the sound : 16 bits, two channels, 48000Hz
//          -debug              Start stopped, in the debugger (Scroll Lock)
//          -type <text>        Type this once it has started. \n is RETURN
//

#include "samcoupe.h"
#include "sam_module.h"
#include "control_module.h"
#include "network_module.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif
#include <string.h>
#include <strings.h>
#include <stdlib.h>

#define FLAT_OUT_US     (14000)
#define REPORT_FRAMES   (500)
#define MOST_LOADED     (4 * 1024 * 1024)

static ROMFILE roms[SAM_ROMS + 1] = {                                               // In SAMROM's order. Only the one that is chosen has to be there
    { "rom30.z5",0x8000,true },{ "rom31.z5",0x8000,true },{ "rom25.z5",0x8000,true },{ "rom21.z5",0x8000,true },{ "rom10.z5",0x8000,true },{ NULL }
};

static int speed = -1;
static bool isROMAsked = false;                                                     // With -rom
static FILE *samples = NULL;                                                        // -samples
static uint32_t framesWanted = 0;
static const char *pictureFile = NULL,*dumpFile = NULL;
static const char *typeText = NULL,*loadFile = NULL;
static bool startsDisk = false;

static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        const char *option = COMArgument(i),*value = COMArgument(i + 1);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (strcmp(option,"-turbo") == 0) SAMSetTurbo(true);
        if (value == NULL) continue;
        if (strcmp(option,"-rom") == 0) {
            int rom = 0;
            while (rom < SAM_ROMS && strcmp(value,SAMROMName(rom)) != 0) rom++;
            if (rom < SAM_ROMS) { SAMSetROM(rom);isROMAsked = true; } else LOG("There is no ROM %s",value);
        }
        if (strcmp(option,"-memory") == 0) SAMSetMemory(atoi(value));
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-load") == 0) loadFile = value;
        if ((strcmp(option,"-1") == 0 || strcmp(option,"-2") == 0) && !DSKInsert(option[1] - '1',value)) LOG("%s can't be used as a disk",value);
        if (strcmp(option,"-samples") == 0) samples = fopen(value,"wb");
    }
}

/**
 * @brief      -load : a disk, from the PC.
 */
static bool _Load(void) {
    FILE *f = fopen(loadFile,"rb");
    uint8_t *data = (f == NULL) ? NULL : malloc(MOST_LOADED);
    const int size = (data == NULL) ? 0 : (int)fread(data,1,MOST_LOADED,f);
    if (f != NULL) fclose(f);
    if (size == 0) { free(data);LOG("%s can't be loaded",loadFile);return false; }
    const char *name = strrchr(loadFile,'/');
    char where[FS_MAXFILENAMESIZE+1];
    snprintf(where,sizeof(where),"/%s",(name == NULL) ? loadFile : name + 1);
    startsDisk = DSKInsertData(0,where,data,size);
    free(data);
    return startsDisk;
}

static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    VIDRedraw();SAMRunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    fwrite(sam.ram,1,SAM_PAGES * SAM_PAGE,f);
    return fclose(f) == 0;
}

/**
 * @brief      Only the ROM that is chosen has to be there. Without it, use another, unless this one was asked for. If there is
 *             none, wait for it.
 */
static bool _CheckROMs(void) {
    if (SAMMissingROMs()[0] == '\0') return true;
    for (int i = 0;i < SAM_ROMS && !isROMAsked;i++) if (SAMHasROM(i)) { SAMSetROM(i);return true; }
    roms[SAMGetROM()].isOptional = false;
    CTLSetWaiting(true);
    if (!ROMLoad("samcoupe",roms,CTLUpdate)) return false;
    CTLSetWaiting(false);
    return true;
}

/**
 * @brief      -samples : a frame's.
 */
static void _SaveSamples(void) {
    static int16_t buffer[2 * 1000];
    static uint32_t part = 0;
    part += (uint32_t)SNDGetSampleFrequency() * (SAM_FRAME_US / 8);
    const int count = part / 125000;
    part %= 125000;
    AUDFill(buffer,count);
    fwrite(buffer,4,count,samples);
}

int MAINPROGRAM(void) {
    STGInitialise();
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    NETInitialise();
    if (!SAMInitialise()) { LOG("Not enough memory");return 1; }
    if (!ROMLoad("samcoupe",roms,CTLUpdate)) return 1;
    SAMSetROMs(roms);
    const bool hasSound = AUDInitialise(SNDGetSampleFrequency());
    INPInitialise();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);
    #endif
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (hasSound && samples == NULL) SNDSetSource(AUDFill);
    if (!_CheckROMs()) return 1;
    if (loadFile != NULL && !_Load()) return 1;
    if (startsDisk) INPStartDisk(); else INPRestart();
    if (typeText != NULL) INPTypeWhenReady(typeText);
    if (speed >= 0) SAMSetSpeed(speed);
    LOG("SAM started");
    SAMSTATISTICS *s = SAMGetStatistics(),last = *s;
    while (COMAppRunning()) {
        const uint64_t from = COMClockMicroseconds();
        bool enough = false;
        CTLUpdate();
        if (MENUpdate()) { COMUpdate();continue; }
        INPUpdate();
        while (SAMUpdate()) {
            INPFrame();
            if (samples != NULL) _SaveSamples();
            enough = framesWanted != 0 && s->frames >= framesWanted;
            if (s->frames % REPORT_FRAMES == 0 && framesWanted == 0) {
                LOG("%d%% busy, %d of %d drawn, %dus out of step",
                    (int)((s->busy - last.busy) * 100 / ((uint64_t)REPORT_FRAMES * SAM_FRAME_US)),
                    (int)(s->drawn - last.drawn),REPORT_FRAMES,s->outOfStep);
                last = *s;
            }
            if (enough || SAMGetSpeed() != 0 || COMClockMicroseconds() - from >= FLAT_OUT_US) break;
        }
        if (enough) break;
        COMUpdate();
    }
    DSKSave();
    if (samples != NULL) fclose(samples);
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
