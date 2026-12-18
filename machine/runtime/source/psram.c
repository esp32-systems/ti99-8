// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      psram.c
//      Purpose :   Dummy PSRAM
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>

uint8_t fakePSRAM[8*1024*1024];                                                 // Same size as on the board.

void PSRInitialise(void) {
}

uint8_t *PSRGetMemoryAddress(void) {
    return fakePSRAM;
}

uint32_t PSRGetMemorySize(void) {
    return sizeof(fakePSRAM);
}

