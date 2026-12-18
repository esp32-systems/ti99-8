// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vdp_module.h
//      Purpose :   V9958 (MSX2+ VDP) emulation, register level interface.
//      Date :      6th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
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
//      The four ports of the V9958 (#98 to #9B on an MSX).
//
#define VDP_PORT_DATA       (0)                                                     // VRAM data (read/write)
#define VDP_PORT_CONTROL    (1)                                                     // Status (read), address and register set up (write)
#define VDP_PORT_PALETTE    (2)                                                     // Palette (write)
#define VDP_PORT_INDIRECT   (3)                                                     // Register indirect (write)

#define VDP_VRAM_SIZE       (0x20000)                                               // 128k of video RAM.

void VDPInitialise(void);                                                           // Reset the VDP and start the display.
APIX void VDPReset(void);                                                           // Power on state.
APIX void VDPWritePort(int port,uint8_t value);                                     // Write to a port.
APIX uint8_t VDPReadPort(int port);                                                 // Read from a port.
APIX bool VDPInterrupt(void);                                                       // State of the INT line (true = asserted).

APIX void VDPWriteRegister(int reg,uint8_t value);                                  // Same as writing value then 0x80+reg to port 1.
APIX uint8_t VDPReadStatus(int reg);                                                // Read S#reg using R#15, then set R#15 back to 0.
APIX void VDPShowText(uint8_t colours,const char *message[],int row,bool centre);   // A message on a TEXT1 (Mode 0) screen.

//
//      Used by the display drivers (the display task on the board, the renderer in the
//      runtime). The output is 240 lines, each shown three times to make 720 ; a line is 320
//      pixels (256 wide modes, each shown twice) or 640 pixels (512 wide modes).
//
//      A line is normally pixel values, a byte each, which VDPGetColour() turns into colours.
//      In the YJK modes (SCREEN 10-12) the picture's lines are VDP_LINE_RGB : 320 colours,
//      each a uint16_t 0RRRRRGGGGGBBBBB (5 bits each, the V9958's output), in the same buffer,
//      which must be 2 byte aligned.
//
#define VDP_DISPLAY_LINES   (240)                                                   // Lines in a frame.
#define VDP_LINE_MAX        (640)                                                   // Most pixels in a line (bytes in the buffer)
#define VDP_LINE_RGB        (-320)                                                  // VDPRenderLine() : 320 RGB colours.

void VDPStartFrame(void);                                                           // Called before the first line of a frame.
void VDPBeamLine(int line);                                                         // Called as each line is scanned out.
int VDPRenderLine(int line,uint8_t *pixels);                                        // Draw a line : returns 320, 640 or VDP_LINE_RGB.
bool VDPLineIsRGB(int line);                                                        // The line would be VDP_LINE_RGB.
void VDPRenderLineLevels(int line,uint32_t *channels,const uint32_t *levels);       // Draw such a line : blue, green, red, 320
                                                                                    // words each, levels[0-31] for each level.
uint16_t VDPGetColour(int index);                                                   // Colour of a pixel value, as RGB 3 bits each (R<<6|G<<3|B)
uint32_t VDPColourVersion(void);                                                    // Changes when VDPGetColour() would change.
