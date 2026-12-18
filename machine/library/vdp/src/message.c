// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      message.c
//      Purpose :   A message on a TEXT1 (Mode 0) screen, for the library and applications.
//      Date :      6th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#include "vdp_module.h"
#include "vdp_module_local.h"
#include "display_module.h"

#define TEXT_WIDTH      (40)
#define TEXT_HEIGHT     (24)

/**
 * @brief      Set the VRAM address to write to.
 *
 * @param[in]  address  VRAM address (below $4000)
 */
static void _VDPSetWrite(uint16_t address) {
    VDPWritePort(VDP_PORT_CONTROL,address & 0xFF);
    VDPWritePort(VDP_PORT_CONTROL,((address >> 8) & 0x3F) | 0x40);
}

/**
 * @brief      Reset the VDP, and show a message in TEXT1 (Mode 0) : 40 x 24 characters,
 *             names at $0000, the system font at $0800, interrupts off.
 *
 * @param[in]  colours  Text colour << 4 | background colour (as R#7), e.g. $F4 white on
 *                      dark blue.
 * @param      message  Lines of text, ending with NULL
 * @param[in]  row      Row of the first line (0-23)
 * @param[in]  centre   true centres each line, false starts them in column 1
 */
void VDPShowText(uint8_t colours,const char *message[],int row,bool centre) {
    VDPReset();
    VDPWriteRegister(0,0x00);                                                       // TEXT1, display on, no interrupts.
    VDPWriteRegister(1,0x50);
    VDPWriteRegister(2,0x00);                                                       // Names at $0000, patterns at $0800
    VDPWriteRegister(4,0x01);
    VDPWriteRegister(7,colours);
    VDPWriteRegister(14,0x00);
    _VDPSetWrite(0x0800);                                                           // The font
    const uint8_t *font = DSPGetSystemFont();
    for (int i = 0;i < 256*8;i++) VDPWritePort(VDP_PORT_DATA,font[i]);
    _VDPSetWrite(0x0000);                                                           // Clear the screen
    for (int i = 0;i < TEXT_WIDTH*TEXT_HEIGHT;i++) VDPWritePort(VDP_PORT_DATA,' ');
    for (int line = 0;message[line] != NULL && row+line < TEXT_HEIGHT;line++) {     // The message
        int length = (int)strlen(message[line]);
        if (length > TEXT_WIDTH) length = TEXT_WIDTH;
        int column = centre ? (TEXT_WIDTH - length) / 2 : 1;
        if (column + length > TEXT_WIDTH) length = TEXT_WIDTH - column;
        _VDPSetWrite((row+line)*TEXT_WIDTH+column);
        for (int i = 0;i < length;i++) VDPWritePort(VDP_PORT_DATA,message[line][i]);
    }
}
