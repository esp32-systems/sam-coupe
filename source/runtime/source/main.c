// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Runtime main program.
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "runtime.h"
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif
#include <string.h>
#include "apphelp.h"                                                                // APP_NAME and APP_HELP (CMake makes it)
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>                                                          // Only in the file with main() : SDL3 needs it on some platforms.

bool isAppRunning = true;

#define FRAME_RATE  (60)                                                            // As the board's display (1280x720, 60Hz).

static uint32_t nextUpdateTime = 0,firstFrameTime = 0,frameNumber = 0;

/**
 * @brief      Is the app still running (for simulator)
 *
 * @return     true if the app is still running.
 */
bool COMAppRunning(void) {
    return isAppRunning;
}


static int exitCode = 0;

/**
 * @brief      Close the runtime, as ESC or closing the window does : COMAppRunning() is
 *             false from now on, so the application's loop ends, and the runtime exits with
 *             the code given. So a test can end itself, and say whether it passed.
 *
 * @param[in]  code  The exit code : 0 is success.
 */
void SYSExit(int code) {
    if (isAppRunning) {
        printf("Exiting with code %d.\n",code);
        exitCode = code;
    }
    isAppRunning = false;
}

/**
 * @brief      Yield, body executed at FRAME_RATE
 *
 * @return     true if a frame was drawn.
 */
bool SYSYield(void) {
    uint32_t now = COMClock();
    if (now >= nextUpdateTime) {                                                    // So do this to limit the repaint rate to the frame rate.
        if (firstFrameTime == 0 || now - nextUpdateTime > 100) {                    // First frame, or fallen behind : start timing again.
            firstFrameTime = now;frameNumber = 0;
        }
        frameNumber++;                                                              // Work out next VSync, from the first frame so
        if (frameNumber == FRAME_RATE) {                                            // it is FRAME_RATE exactly, not whole ms apart.
            firstFrameTime += 1000;frameNumber = 0;                                 // (A second's worth : start from there.)
        }
        nextUpdateTime = firstFrameTime + frameNumber * 1000 / FRAME_RATE;
        if (SYSPollUpdate() == 0) isAppRunning = false;                             // Redraw
        return true;
    }
    return false;
}

/**
 * @brief      Main program.
 *
 * @param[in]  argc  The count of arguments
 * @param      argv  The arguments array
 *
 * @return     { description_of_the_return_value }
 */


/**
 * @brief      --help : how to run it.
 */
static void _Help(void) {
    printf("Usage : %s [file] [options]\n\n",APP_NAME);
    printf("  file             start this : it can be anywhere on the PC\n");
    printf("  -start <file>    start one that is on the storage\n\n");
    printf("Runtime options :\n");
    printf("  -storage <dir>   the directory used as the storage (the board's SD card) :\n");
    printf("                   the current directory if not given\n");
    printf("  -headless        no window or sound\n");
    #ifdef CPU_DEBUGGER
    printf("  -debug           start in the CPU debugger\n");
    #endif
    printf("  -control [port]  the serial link (scripts/control.py) on TCP port 6565, or another\n");
    printf("  -uart            the UART on TCP port 6511\n");
    printf("  --help           show this, and stop\n\n");
    printf("Files on the storage are found in the storage directory, and can be in directories\n");
    printf("in it (games/name).\n");
    if (APP_HELP[0] != '\0') printf("\n%s options :\n%s",APP_NAME,APP_HELP);
}

static bool unattended = false;
bool SYSIsUnattended(void) { return unattended; }
const char *SYSProgramDirectory(void) { const char *path = SDL_GetBasePath();return path == NULL ? "" : path; }

int main(int argc,char *argv[]) {
    bool headless = false,debug = false,control = false;
    if (!SYSSetArguments(argc,argv)) return 1;                                      // (The application may have its own.)
    for (int i = 1;i < argc;i++) {                                                  // Options
        if (strcmp(argv[i],"--help") == 0 || strcmp(argv[i],"-help") == 0 ||        // --help : how to run it
            strcmp(argv[i],"-h") == 0) { _Help();return 0; }
        if (strcmp(argv[i],"-storage") == 0 && i+1 < argc) storageDirectory = argv[i+1]; // -storage <dir> : the SD card
        if (strcmp(argv[i],"-headless") == 0) headless = true;                      // -headless : no window or sound
        if (strcmp(argv[i],"-debug") == 0) debug = true;                            // -debug : start in the CPU debugger
        if (strcmp(argv[i],"-control") == 0) {                                      // -control : the serial link on TCP
            control = true;
            int port = (i + 1 < argc && atoi(argv[i+1]) != 0) ? atoi(argv[i+1]) : 6565; // (or another)
            if (!SERListen(port)) { printf("Can't listen on port %d.\n",port);return 1; }
        }
        if (strcmp(argv[i],"-uart") == 0 && !SERListenUart(6511)) {                 // -uart : the UART on TCP
            printf("Can't listen on port 6511.\n");
            return 1;
        }
    }
    if (headless && debug && !control) {                                            // It couldn't be seen, or left.
        printf("-debug and -headless can only be used together with -control.\n");
        return 1;
    }
    #ifdef CPU_DEBUGGER
    if (debug) DBGStartStopped();
    #endif
    unattended = headless && !control;
    SYSOpen(false,headless);                                                        // Start SDL and Mouse/Controller/Sound that use it
    const int result = MAINPROGRAM();                                               // Run the program
    SYSClose();                                                                     // Close down
    return (exitCode != 0) ? exitCode : result;
}
