// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      psram_module.h
//      Purpose :   PSRAM External module
//      Date :      4th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"

//
//      A block of the board's PSRAM (32MB, which also holds the display's frame buffer and
//      anything else ESP-IDF allocates there), for the application. It is cached.
//
void PSRInitialise(void);                                                           // Allocate the block.
uint8_t *PSRGetMemoryAddress(void);                                                 // Its address (NULL if none)
uint32_t PSRGetMemorySize(void);                                                    // and size in bytes (0 if none).
