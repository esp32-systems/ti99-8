// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      speech.c
//      Purpose :   The built in speech : the library's TMS5200 / TMS5220 and the 32K speech
//                  ROM, on the machine.
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Read at $9000 and written at $9400 in 4A mode, read and written at $F820 natively
//      (memory.c). The chip makes its 8000 samples a second as the machine runs, a share
//      each scan line, so it keeps the machine's time ; video.c mixes them with the sound
//      chip's. The real chip holds READY while it is busy : not done here.
//
// *******************************************************************************************
// *******************************************************************************************

#include "machine.h"

static uint32_t lineStep;                                                           // Samples a line, * 65536,
static uint32_t lineSamples;                                                        // and those due.

static uint8_t _Read(uint16_t address) {
    (void)address;
    return TMS52Read();
}

static void _Write(uint16_t address,uint8_t data) {
    (void)address;
    TMS52Write(data);
}

/**
 * @brief      Start : the ROM, the ports, the rate (lines a second).
 */
void SPCInitialise(int linesPerSecond) {
    TMS52SetROM(speechROM,sizeof(speechROM));
    TMS52Reset();
    lineStep = (uint32_t)(((uint64_t)TMS52_RATE << 16) / linesPerSecond);
    MEMSetDevice(MEMD_SPEECH,_Read,_Write);
}

void SPCReset(void) {
    TMS52Reset();
}

/**
 * @brief      A scan line has passed : the samples due.
 */
void SPCEndLine(void) {
    lineSamples += lineStep;
    TMS52Run((int)(lineSamples >> 16));
    lineSamples &= 0xFFFF;
}
