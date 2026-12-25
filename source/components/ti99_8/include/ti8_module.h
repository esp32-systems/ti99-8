// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_module.h
//      Purpose :   The TI-99/8, running on the display, interface.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdio.h>
#include "common_module.h"
#include "roms_module.h"

#define TI8_CLOCK_HZ        (10738635 / 4)                                          // CLKOUT : the crystal / 4
#define TI8_MAX_SPEED       (16)                                                    // Times real speed ; 0 is flat out

//
//      The ROMs (ti8_roms.c). ROMLoad() these, then TI8JoinROMs(), before the first TI8Reset().
//
ROMFILE *TI8GetROMFiles(void);
bool TI8JoinROMs(void);
//
//      The machine (ti8_machine.c)
//
bool TI8Initialise(void);                                                           // The display, sound and storage must be started
void TI8Reset(void);                                                                // Power off and on ; the cartridge stays in
bool TI8RunFrame(bool draw);
uint32_t TI8GetFrameCount(void);                                                    // Frames run since it started
uint8_t TI8Peek(uint16_t address);                                                  // As the CPU sees it, with no effect on the hardware
void TI8Poke(uint16_t address,uint8_t data);                                        // As the CPU does
uint8_t TI8PhysicalPeek(uint32_t address);                                          // 24 bits. Memory only, else $FF
void TI8PhysicalPoke(uint32_t address,uint8_t data);                                // RAM only
int TI8GetText(int row,char *text);                                                 // A row of the screen, 0-23 : 32 or 40 characters
void TI8RunCPU(uint64_t until);                                                     // To this cycle
void TI8StepCPU(void);                                                              // One instruction
void TI8SetFiftyHz(int on);                                                         // The TMS9129, not the TMS9118. Resets
int TI8GetFiftyHz(void);
void TI8SetExpansion(int on);                                                       // The 128K of expansion RAM. Resets
int TI8GetExpansion(void);
void TI8GetDebugInfo(int item,const char **name,char *value);                       // The debugger's lines, 0-5
bool TI8SaveState(const char *fileName);                                            // Memory, registers and VRAM (-dump)
bool TI8WriteStateText(const char *fileName);                                       // -state
//
//      Cartridges (ti8_insert.c). File names are on the storage (the SD card) ; in the runtime, a file on
//      the PC is used if there is one of that name.
//
bool TI8InsertCartridge(const char *name);                                          // NULL : none. Resets
const char *TI8GetCartridge(void);                                                  // Its file, or NULL
const char *TI8GetCartridgeError(void);                                             // Why the last didn't go in
//
//      The display (ti8_display.c)
//
void TI8ClearDisplay(void);                                                         // And draw it all next time
void TI8DrawPicture(void);                                                          // The lines that have changed
void TI8WritePicture(FILE *f);
//
//      Typing (ti8_typing.c)
//
void TI8WaitControls(void);                                                         // Ignore what is down now, until it is let go
void TI8Type(const char *text);                                                     // \n is ENTER, \p a second's pause, \cX CTRL X
int TI8TypingLeft(void);                                                            // Characters
void TI8SetBoot(char choice);                                                       // Choose this from the menu when it starts. After a reset
//
//      Running it at the right speed (ti8_run.c)
//
bool TI8Update(void);                                                               // Run a frame if it is time : true if it did
void TI8SetSpeed(int times);                                                        // 1-16 ; 0 flat out
int TI8GetSpeed(void);
uint32_t TI8FrameMicroseconds(void);                                                // How long a frame takes, at the speed
void TI8Pause(bool on);
bool TI8IsPaused(void);
void TI8RunFrames(uint32_t frames);                                                 // Run them, then pause
uint32_t TI8FramesLeft(void);
uint32_t TI8GetFramesDrawn(void);                                                   // Ever
void TI8DrawNextFrame(void);                                                        // Whatever the speed (a screenshot)
const char *TI8BuildCommit(void);
//
//      Tests, on the PC only (ti8_testing.c). Each writes a file, finished by TI8TestClose.
//
#ifdef RUNTIME
bool TI8TestOption(const char *option,const char *value);                           // -trace, -sound ... : false if it isn't one
void TI8TestClose(void);
#endif
//
//      Where the main loop's time goes, in TI8CycleCount() units (totals, for PROFILE).
//
uint32_t TI8CycleCount(void);                                                       // (ti8_profile.c)
uint32_t TI8CycleRate(void);                                                        // A second
//
enum { PROF_MACHINE,PROF_VIDEO,PROF_CONTROL,PROF_MENU,PROF_UPDATE,PROF_COUNT };
extern uint64_t ti8Profile[PROF_COUNT];
#define PROFILE_START()     uint32_t _profileTime = TI8CycleCount()
#define PROFILE_NEXT(n)     { uint32_t _t = TI8CycleCount();ti8Profile[n] += _t - _profileTime;_profileTime = _t; }
extern uint64_t ti8BusyMicroseconds;                                                // Time in TI8RunFrame
