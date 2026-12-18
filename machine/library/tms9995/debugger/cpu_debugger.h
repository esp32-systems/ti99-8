// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_debugger.h
//      Purpose :   TMS9995 debugger, on the board and in the runtime.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Compiled when CPU_DEBUGGER is defined (the library and the runtime define it).
//      cpu_execute.h then calls its run loop CPUExecuteInstructions(), and defines
//      CPUExecute() to call DBGExecute(), which runs it at full speed : the CPU stops
//      itself before the instruction at a breakpoint (tms9995.breakA / breakB). F6 stops
//      it ; the runtime's -debug option starts it stopped.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

struct SDL_Surface;

void DBGSetResetHandler(void (*handler)(void));                                    // What F1 does (default CPUReset)
void DBGStartStopped(void);                                                         // Start in the debugger (-debug)
void DBGStop(void);                                                                 // Stop into it (as F6), when it next runs
int DBGExecute(int cycles);                                                         // CPUExecute(), under the debugger
int DBGDisassemble(uint16_t address,char *buffer);                                  // One instruction, returns its length.
int DBGStepOverAddress(uint16_t address);                                           // After a call (BL, BLWP, XOP) there,
                                                                                    // else -1.
bool DBGRender(struct SDL_Surface *surface);                                        // Runtime, each frame : draws the debugger
                                                                                    // screen if it is showing (true if it did).
bool DBGRenderLine(int line,uint16_t *rgb);                                         // Board, each display line : 320 RGB555
                                                                                    // colours, true if the debugger is showing.

//
//      Defined in cpu_execute.h, with the application's memory macros.
//
int CPUExecuteInstructions(int cycles);                                             // The emulator's run loop.
uint8_t CPUPeek(uint16_t address);                                                  // Read memory, no side effects (CPU_PEEK).
