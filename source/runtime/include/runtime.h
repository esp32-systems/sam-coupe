// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      runtime.h
//      Purpose :   Runtime header
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

//
//      Low level stuff implemented directly.
//
#include "common_module.h"
#include "usb_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "storage_module.h"

#include <SDL3/SDL.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#include <stdarg.h>

#define __in_flash()

void SYSOpen(bool muteSound,bool headless);
bool SERListen(int port);
bool SERListenUart(int port);
void SYSSetArguments(int argc,char *argv[]);                                        // For COMArgument()                                                           // -control : the serial link is TCP
int SYSPollUpdate(void);
void SYSClose(void);
void SYSRectangle(SDL_Rect *rc,int colour);
SDL_Surface *SYSGetSurface(void);

void RNDRender(SDL_Surface *surface);

void KBDProcessEvent(int scanCode,int modifiers,bool isDown);
void USBDispatchPacket(USBREPORT *r);
void SYSUpdateMouse(int wheel);
void CTLProcessEvent(SDL_Event *e);

int32_t FSMapErrorCode(void);
int32_t FSGetValidateHandle(int32_t handle, bool isDirectory,void **fsObjectPtr);
void FSInitialise(void);
void FSCDInitialise(void);
char *FSCDMapCurrentName(char *name);
extern const char *storageDirectory;                                                // The storage (SD card) : -storage, or the current directory.
bool FSProcessFileName(char **pFileName);
bool FSProcessNewName(char **pFileName);                                            // The last part is as given.
void FSMakeShortName(const char *directory,const char *name,char *shortName);
int32_t FSAllocateRecord(bool isDirectory);
void FSFreeRecord(int32_t handle);

#define CHECKFSAVAILABLE() {}

void SOUNDOpen(void);
void SOUNDClose(void);
extern bool soundMuted;                                                             // SYSOpen() muted the sound.
void SOUNDPlay(void);
void SOUNDStop(void);
void _SNDBeepMix(int16_t *left,int16_t *right);                                     // Add the beep to a sample (beep.c).
void _SNDSampleMix(int16_t *left,int16_t *right);                                   // Add the samples playing (sample.c).
