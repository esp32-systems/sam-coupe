// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      system.c
//      Purpose :   System code
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

static SDL_Window *mainWindow = NULL;
static SDL_Surface *mainSurface = NULL;

static int startTime = 0,endTime = 0,frameCount = 0;

#define RED(x) ((((x) >> 8) & 0xF) * 17)
#define GREEN(x) ((((x) >> 4) & 0xF) * 17)
#define BLUE(x) ((((x) >> 0) & 0xF) * 17)

bool soundMuted = false;                                                            // SYSOpen() muted the sound : it stays off.
static bool headless = false;                                                       // -headless : no window, no sound.

/**
 * @brief      Open the main window and start everything off
 *
 * @param[in]  muteSound  Mute sound on simulator
 * @param[in]  isHeadless No window, keyboard, mouse, gamepads or sound (-headless) : the
 *                        display is still emulated a frame at a time, but not drawn. For
 *                        tests, which end with JMP $FFFF, run without a display.
 */
void SYSOpen(bool muteSound,bool isHeadless) {
    headless = isHeadless;
    soundMuted = muteSound || headless;
    if (headless) {
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER,"dummy");                                 // The sound is made, but not heard.
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS,"1");                               // Ctrl-C and kill still stop it.
        if (!SDL_Init(SDL_INIT_AUDIO)) {
            exit(printf( "SDL could not initialize! SDL_Error: %s\n", SDL_GetError()));
        }
        SOUNDOpen();SOUNDPlay();
        startTime = COMClock();
        return;
    }

    if (!SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMEPAD))    {             // Try to initialise SDL Video and Audio
        exit(printf( "SDL could not initialize! SDL_Error: %s\n", SDL_GetError()));
    }
    mainWindow = SDL_CreateWindow("SAM Coupe",                                  // Try to create a window,
                            DSP_WIDTH,DSP_HEIGHT,SDL_WINDOW_RESIZABLE);             // the size of the display.
    if (mainWindow == NULL) {
        exit(printf( "Window could not be created! SDL_Error: %s\n", SDL_GetError() ));
    }

    mainSurface = SDL_GetWindowSurface(mainWindow);                                 // Get a surface to draw on.
    DSPInitialise();                                                                // The frame buffer.

    SOUNDOpen();                                                                    // Open the sound device,
    if (!muteSound) SOUNDPlay();                                                    // and start it.

    SDL_HideCursor();                                                               // Hide mouse cursor
    startTime = COMClock();
}


static int isRunning = -1;                                                          // Is app running

/**
 * @brief      Check the SDL message queue, update mouse and keyboard, update display.
 *
 * @return     { description_of_the_return_value }
 */
int SYSPollUpdate(void) {
    if (headless) {                                                                 // Headless : no events, and the frame
        frameCount++;                                                               // is emulated but not drawn.
        RNDRender(NULL);
        return isRunning;
    }
    SDL_Event event;
    while (SDL_PollEvent(&event)) {                                                 // While events in event queue.
        if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {   // Handle other keys, which may go up or down.
            KBDProcessEvent(event.key.scancode,SDL_GetModState(),event.type == SDL_EVENT_KEY_DOWN);
        }
        if (event.type == SDL_EVENT_MOUSE_MOTION || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN // Mouse button/position update
                                                        || event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            SYSUpdateMouse(0);
        }
        if (event.type == SDL_EVENT_MOUSE_WHEEL) {                                  // Handle scroll wheel events.
            int dy = event.wheel.integer_y;                                         // Whole clicks, +ve away from the user.
            if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) dy = -dy;          // Undo "natural" scrolling, as USB reports are not flipped.
            if (dy != 0) SYSUpdateMouse(dy);
        }
        if (event.type >= SDL_EVENT_GAMEPAD_AXIS_MOTION && event.type <= SDL_EVENT_GAMEPAD_REMOVED) {
            CTLProcessEvent(&event);                                                // Gamepads.
        }
        if (event.type == SDL_EVENT_QUIT) {                                         // Exit on Alt+F4 etc.
            isRunning = 0;
        }
    }
    frameCount++;
    mainSurface = SDL_GetWindowSurface(mainWindow);                                 // (It changes if the window is resized.)
    RNDRender(mainSurface);                                                         // (The debugger draws on the frame buffer.)
    SDL_UpdateWindowSurface(mainWindow);                                            // And update the main window.  
    return isRunning;
}

/**
 * @brief      Close down everything
 */
void SYSClose(void) {
    endTime = COMClock();
    if (mainWindow != NULL) SDL_DestroyWindow(mainWindow);                          // Destroy working window
    SOUNDStop();                                                                    // Shut audio up.
    SOUNDClose();
    SDL_Quit();                                                                     // Exit SDL.
    printf("Frame Rate %.2f\n",frameCount/((endTime-startTime)/1000.0));
}


/**
 * @brief      Return the drawing surface
 *
 * @return     SDL Surface pointer
 */
SDL_Surface *SYSGetSurface(void) {
    return mainSurface;
}

/**
 * @brief      Draw arectangle on the working surface
 *
 * @param      rc      Rectangle dimensions
 * @param[in]  colour  Fill Colour
 */
void SYSRectangle(SDL_Rect *rc,int colour) {
    if (mainSurface == NULL) return;                                                // (Headless)
    SDL_FillSurfaceRect(mainSurface,rc,SDL_MapSurfaceRGB(mainSurface,RED(colour),GREEN(colour),BLUE(colour)));
}


