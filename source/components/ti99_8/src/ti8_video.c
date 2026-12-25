// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_video.c
//      Purpose :   The VDP on the machine : its ports, its lines, and its text.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The VDP is the library's V9938, used in its TMS9918 modes. Its ports : address bit 1 chooses data (0) or the
//      status or register port (1), its ports 0 and 1. Its interrupt goes to the 9901's INT2.
//

#include "ti8_local.h"
#include "vdp_module.h"
#include "vdp_module_local.h"

static inline void _Interrupt(void) { T9901SetInput(2,VDPInterrupt()); }

static uint8_t _Read(uint16_t address) {
    VAQVDPWait();
    const uint8_t b = VDPReadPort((address >> 1) & 1);
    if (address & 2) _Interrupt();                                                  // Reading the status clears it
    return b;
}

static void _Write(uint16_t address,uint8_t data) {
    VAQVDPWait();
    VDPWritePort((address >> 1) & 1,data);
    if (address & 2) _Interrupt();                                                  // The enable may have changed
}

void VIDInitialise(void) { MEMSetDevice(MEMD_VDP,_Read,_Write); }

void VIDReset(void) {
    VDPReset();
    _Interrupt();
}

/**
 * @brief      The beam has done a line of the frame : draw it, and the VDP's flags and interrupt.
 */
void VIDEndLine(int line,bool draw) {
    if (line == 0) VDPStartFrame();
    if (line < VDP_DISPLAY_LINES) { VIDDrawLine(line,draw);VDPBeamLine(line); }
    _Interrupt();
}

uint8_t VIDGetRegister(int n) { return vdp.reg[n & 63]; }

/**
 * @brief      A row of the screen as text, from the name table : the characters 32-127, and BASIC's (the
 *             character + $60) ; others are '.'.
 *
 * @param[in]  row   0-23
 * @param      text  41 characters' room
 *
 * @return     The columns : 40 in the text mode, else 32.
 */
int VIDScreenText(int row,char *text) {
    const int columns = (vdp.reg[1] & 0x10) ? 40 : 32;
    const uint32_t base = (uint32_t)(vdp.reg[2] & 0x0F) << 10;
    for (int x = 0;x < columns;x++) {
        uint8_t c = vdpVRAM[(base + row * columns + x) & 0x3FFF];
        if (c >= 0x80 && c < 0xE0) c -= 0x60;
        text[x] = (c >= 32 && c < 127) ? (char)c : '.';
    }
    text[columns] = '\0';
    return columns;
}
