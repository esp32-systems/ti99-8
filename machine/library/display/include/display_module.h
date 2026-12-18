// *******************************************************************************************
// *******************************************************************************************
//
//      Name :       display_module.h
//      Purpose :    Display : the board's HDMI output, showing the machine's picture.
//      Date :       11th December 2026
//      Author :     Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <ctype.h>
#include <common_module.h>

//
//      The HDMI output is 1280 x 720, 60Hz. The picture (see output_module.h), 640 x 480, is
//      drawn on it 1.5 times the size, 960 x 720, in the middle.
//
void DSPInitialise(void);                                                           // Start the display (on core 1).
uint8_t *DSPGetSystemFont(void);                                                    // 8x8 MSX font, characters 0-255.
APIX uint32_t DSPGetLateLines(void);                                                // Lines not drawn in their time.
typedef bool (*DSPLINEOVERRIDE)(int line,uint16_t *rgb);                            // Draws a line (320 RGB555) instead of
void DSPSetLineOverride(DSPLINEOVERRIDE override);                                  // the video, when it returns true. Line 0-239.
