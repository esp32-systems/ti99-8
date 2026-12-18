// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      common_module.h
//      Purpose :   Common include files
//      Date :      11th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>

#define APIX

//
//      Where files are kept : 1 (the default) the microSD card, 0 a USB key on the board's
//      hub. It is here, rather than in the storage part, because the USB part needs it too
//      (TinyUSB's mass storage support is only built for a USB key).
//
#ifndef USESDCARD
#define USESDCARD           (1)
#endif

#ifdef DEBUG
#define LOG   COMPrint
#define ASSERT(x) if (!(x)) ERROR("Assert")
#else
#define LOG(...)    {}
#define ASSERT(x)   {}
#endif

#define ERROR(x) COMError(x,__LINE__,__FILE__)

typedef void (*COMUPDATEFUNCTION)(void);

void COMInitialise(void);
APIX void COMWrite(char *s);
void COMPrint(char *format,...);
void COMError(char *msg,int line,char *fileName);

APIX uint32_t COMClock(void);
APIX uint64_t COMClockMicroseconds(void);
APIX uint32_t COMGetFreeSystemMemory(void);
APIX void COMWait(uint32_t ms);

bool COMAppRunning(void);
void COMAddUpdateFunction(COMUPDATEFUNCTION updateFunc);
void COMUpdate(void);
APIX char *COMPlatformName(void);
APIX void COMSerialWrite(uint8_t byte);                                             // The serial link (control.py) : on
APIX void COMSerialWriteBlock(const uint8_t *data,int count);                       // the board the USB-C port, on the PC
APIX int COMSerialRead(void);                                                       // TCP (-control) or the terminal.
APIX void COMSetLogging(bool on);                                                   // The log off while it is used.
APIX bool COMUartWrite(uint8_t byte);                                               // The UART (on the board UART0, on the
APIX int COMUartRead(void);                                                         // UEXT connector) : next byte, or -1.

//
//      The application's main function is MAINPROGRAM() : in the runtime, the SDL wrapper
//      calls it, with the command line ; on the board, app_main() (in common.c) does, with
//      none (argc 0).
//
#ifdef RUNTIME
bool SYSYield(void);
void SYSExit(int code);                                                             // Close the runtime, with an exit code
#define KEEPINRAM(x) x
#else
#include "esp_attr.h"
#define KEEPINRAM(x) IRAM_ATTR x
void *COMGetI2CBus(void);                                                           // The board's I2C bus (an
                                                                                    // i2c_master_bus_handle_t) : HDMI and audio.
#endif
#define USEFLASH
#define MAINPROGRAM MainApplication
int MAINPROGRAM(int argc,char *argv[]);
