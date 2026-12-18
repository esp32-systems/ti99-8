// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      runtime.h
//      Purpose :   Runtime header
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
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
#include "psram_module.h"
#include "storage_module.h"
#include "sound_module.h"

#include <SDL3/SDL.h>
#include <unistd.h> 
#include <sys/stat.h>
#include <errno.h>
#include <stdarg.h>

#define AS_SCALEX   (2)
#define AS_SCALEY   (2)

bool SERListen(int port);                                                           // -control : the serial link on TCP
bool SERListenUart(int port);                                                       // -serial : the UART on TCP
void SYSOpen(bool muteSound,bool headless);
int SYSPollUpdate(void);
void SYSClose(void);
void SYSRectangle(SDL_Rect *rc,int colour);
SDL_Surface *SYSGetSurface(void);

void RNDRender(SDL_Surface *surface);
void RNDSaveScreen(const char *fileName);

void KBDProcessEvent(int scanCode,int modifiers,bool isDown);
void USBDispatchPacket(USBREPORT *r);
void SYSUpdateMouse(int wheel);
void CTLProcessEvent(SDL_Event *e);

int32_t FSMapErrorCode(void);
int32_t FSGetValidateHandle(int32_t handle, bool isDirectory,void **fsObjectPtr);
void FSInitialise(void);
bool FSProcessFileName(char **pFileName);
int32_t FSAllocateRecord(bool isDirectory);
void FSFreeRecord(int32_t handle);
void FSCDInitialise(void);
char *FSCDMapCurrentName(char *name);
extern const char *storageDirectory;                                                // The storage (SD card) : -storage, or the current directory.

#define CHECKFSAVAILABLE() if (!STGIsAvailable()) return FSERR_STORAGE              // Starts it, the first time.

void SOUNDOpen(void);
void SOUNDClose(void);
extern bool soundMuted;                                                             // SYSOpen() muted the sound.
void SOUNDPlay(void);
void SOUNDStop(void);
void SOUNDWavOpen(const char *fileName);
void SOUNDWavFrame(void);
void SOUNDWavClose(void);
