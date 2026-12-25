// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tms5220_module.h
//      Purpose :   The TMS5200 / TMS5220 speech synthesizer (LPC-10, 8kHz) and its TMS6100
//                  style speech ROM.
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The CPU writes commands (or, speaking external, speech data) and reads the status
//      (or the byte a Read Byte fetched). The machine calls TMS52Run() as it runs, with the
//      number of the chip's samples (8000 a second) that are due : the chip works in the
//      machine's time, so its status is right at any speed. The samples go into a buffer,
//      which TMS52GetSample() empties at the output's rate.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

#define TMS52_RATE      (8000)                                                      // The chip's samples a second.

void TMS52Reset(void);                                                              // Power on : silent, the FIFO empty.
void TMS52SetROM(const uint8_t *rom,uint32_t size);                                 // The speech ROM (as dumped).
void TMS52SetSampleRate(int rate);                                                  // The output's samples a second.
APIX void TMS52Write(uint8_t data);                                                 // A byte written by the CPU.
APIX uint8_t TMS52Read(void);                                                       // A byte read by the CPU.
void TMS52Run(int samples);                                                         // Make samples (at 8kHz).
int16_t TMS52GetSample(void);                                                       // The next output sample.
bool TMS52Talking(void);                                                            // Talk status (the checks).
uint32_t TMS52Frames(void);                                                         // Frames spoken since the reset.
