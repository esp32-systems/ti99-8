// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ports.c
//      Purpose :   V9938 ports, registers and status registers.
//      Date :      6th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "vdp_module.h"
#include "vdp_module_local.h"
#include "display_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

VDPSTATE vdp;                                                                       // All the VDP's state
uint8_t *vdpVRAM = NULL;                                                            // Video RAM : on the heap, as on the board
                                                                                    // 128K of .bss stops it starting.
#ifndef RUNTIME
portMUX_TYPE vdpLock = portMUX_INITIALIZER_UNLOCKED;
#endif

//
//      The MSX2 BIOS palette (R,G,B 0-7), which the VDP is reset to here.
//
static const uint8_t defaultPalette[16][3] = {
    {0,0,0},{0,0,0},{1,6,1},{3,7,3},{1,1,7},{2,3,7},{5,1,1},{2,6,7},
    {7,1,1},{7,3,3},{6,6,1},{6,6,4},{1,4,1},{6,2,5},{5,5,5},{7,7,7}
};

/**
 * @brief      Reset the VDP to its power on state : registers zero (so the display is
 *             blanked), VRAM clear, the MSX2 palette.
 */
void VDPReset(void) {
    if (vdpVRAM == NULL) {                                                          // Internal RAM : it is read for
        #ifdef RUNTIME                                                              // every line drawn.
        vdpVRAM = malloc(VDP_VRAM_SIZE);
        #else
        vdpVRAM = heap_caps_malloc(VDP_VRAM_SIZE,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (vdpVRAM == NULL) {                                                      // Else PSRAM (the TI-99/8 : its
            vdpVRAM = heap_caps_malloc(VDP_VRAM_SIZE,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);    // memory fills the
            LOG("VRAM in PSRAM");                                                   // internal RAM).
        }
        #endif
        if (vdpVRAM == NULL) { ERROR("No memory for VRAM");return; }
    }
    uint32_t version = vdp.colourVersion;
    memset(&vdp,0,sizeof(vdp));
    memset(vdpVRAM,0,VDP_VRAM_SIZE);
    for (int i = 0;i < 16;i++) {
        vdp.palette[i][0] = (defaultPalette[i][0] << 4) | defaultPalette[i][2];
        vdp.palette[i][1] = defaultPalette[i][1];
    }
    vdp.colourVersion = version + 1;
}

/**
 * @brief      Reset the VDP and start the display.
 */
void VDPInitialise(void) {
    static bool isInitialised = false;
    if (isInitialised) return;
    isInitialised = true;
    VDPReset();
    DSPInitialise();
}

/**
 * @return     The current screen mode, from the mode bits in R#0 and R#1.
 */
VDPSCREENMODE KEEPINRAM(VDPGetScreenMode)(void) {
    return (VDPSCREENMODE)(((vdp.reg[0] & 0x0E) << 1) |                             // M5 M4 M3
                           ((vdp.reg[1] & 0x08) >> 2) |                             // M2
                           ((vdp.reg[1] & 0x10) >> 4));                             // M1
}

/**
 * @return     true in the modes where the VRAM address is 14 bits plus R#14, without carry
 *             into R#14 (the TMS9918 modes).
 */
static bool _VDPIs16kMode(void) {
    VDPSCREENMODE m = VDPGetScreenMode();
    return m == VM_TEXT1 || m == VM_GRAPHIC1 || m == VM_GRAPHIC2 || m == VM_MULTICOLOUR;
}

/**
 * @brief      Advance the VRAM address after a port 0 access.
 */
static void _VDPIncrementAddress(void) {
    if (_VDPIs16kMode()) {
        vdp.address = (vdp.address & 0x1C000) | ((vdp.address + 1) & 0x3FFF);      // Wraps within 16k.
    } else {
        vdp.address = (vdp.address + 1) & 0x1FFFF;                                  // Carries into R#14.
        vdp.reg[14] = vdp.address >> 14;
    }
}

/**
 * @brief      Write to a control register, with its side effects.
 *
 * @param[in]  reg    Register number
 * @param[in]  value  Value written
 */
void VDPRegisterWritten(int reg,uint8_t value) {
    if (reg > 46 || (reg >= 24 && reg < 32)) return;                                // No such register (R#25-R#27
                                                                                    // are the V9958's).
    uint8_t old = vdp.reg[reg];
    vdp.reg[reg] = value;
    switch(reg) {
        case 0:                                                                     // Mode change may change the colours
            if (((old ^ value) & 0x0E) != 0) vdp.colourVersion++;                  // (G7 uses its own).
            break;
        case 1:
            if (((old ^ value) & 0x18) != 0) vdp.colourVersion++;
            break;
        case 7:
            vdp.colourVersion++;                                                    // Border may be a G7 colour.
            break;
        case 8:
            if (((old ^ value) & R8_TP) != 0) vdp.colourVersion++;
            break;
        case 13:                                                                    // Blink period : restart blinking.
            vdp.blinkOn = (value >> 4) != 0;
            vdp.blinkCounter = vdp.blinkOn ? (value >> 4) * 10 : (value & 0x0F) * 10;
            break;
        case 14:                                                                    // VRAM address bits 14-16.
            vdp.reg[14] = value & 7;
            vdp.address = (vdp.address & 0x3FFF) | ((uint32_t)(value & 7) << 14);
            break;
        case 15:
            vdp.reg[15] = value & 0x0F;
            break;
        case 16:                                                                    // Palette pointer resets the palette latch.
            vdp.reg[16] = value & 0x0F;
            vdp.paletteLatched = false;
            break;
        case 44:                                                                    // Colour register, data for HMMC/LMMC
            VDPCommandColourWritten(value);
            break;
        case 46:                                                                    // Command register.
            VDPCommandStart(value);
            break;
    }
}

/**
 * @brief      Write a register, as if written to port 1.
 */
void VDPWriteRegister(int reg,uint8_t value) {
    VDPWritePort(VDP_PORT_CONTROL,value);
    VDPWritePort(VDP_PORT_CONTROL,0x80 | (reg & 0x3F));
}

/**
 * @brief      Write to a port.
 *
 * @param[in]  port   Port number 0-3
 * @param[in]  value  Value to write
 */
void VDPWritePort(int port,uint8_t value) {
    switch(port & 3) {
        case VDP_PORT_DATA:                                                         // VRAM write.
            vdp.controlLatched = false;
            vdpVRAM[vdp.address] = value;
            vdp.readAhead = value;
            _VDPIncrementAddress();
            break;

        case VDP_PORT_CONTROL:
            if (!vdp.controlLatched) {                                              // First byte : data or address low.
                vdp.controlLatch = value;
                vdp.controlLatched = true;
            } else {
                vdp.controlLatched = false;
                if (value & 0x80) {                                                 // Register write.
                    VDPRegisterWritten(value & 0x3F,vdp.controlLatch);
                } else {                                                            // VRAM address.
                    vdp.address = ((uint32_t)vdp.reg[14] << 14) | ((value & 0x3F) << 8) | vdp.controlLatch;
                    if ((value & 0x40) == 0) {                                      // Read : fetch the first byte.
                        vdp.readAhead = vdpVRAM[vdp.address];
                        _VDPIncrementAddress();
                    }
                }
            }
            break;

        case VDP_PORT_PALETTE:
            if (!vdp.paletteLatched) {                                              // First byte : red and blue.
                vdp.paletteLatch = value;
                vdp.paletteLatched = true;
            } else {                                                                // Second byte : green.
                vdp.paletteLatched = false;
                int p = vdp.reg[16] & 0x0F;
                vdp.palette[p][0] = vdp.paletteLatch & 0x77;
                vdp.palette[p][1] = value & 0x07;
                vdp.reg[16] = (p + 1) & 0x0F;
                vdp.colourVersion++;
            }
            break;

        case VDP_PORT_INDIRECT: {
            int reg = vdp.reg[17] & 0x3F;
            if (reg != 17) VDPRegisterWritten(reg,value);                          // R#17 can't be written this way.
            if ((vdp.reg[17] & 0x80) == 0) {                                        // Auto increment.
                vdp.reg[17] = (reg + 1) & 0x3F;
            }
            break;
        }
    }
}

/**
 * @return     true during horizontal retrace (approximately).
 */
static bool _VDPHorizontalRetrace(void) {
    #ifdef RUNTIME
    static bool hr = false;                                                         // The runtime draws whole frames, so it just
    hr = !hr;                                                                       // changes on each read.
    return hr;
    #else
    uint32_t t = (uint32_t)(COMClockMicroseconds() - vdp.beamTime) % 32;           // A display line is 31.8us, of which about 25.4us
    return t >= 25;                                                                 // is the picture.
    #endif
}

/**
 * @return     true during vertical retrace : the top and bottom borders, and blanking.
 */
static bool _VDPVerticalRetrace(void) {
    #ifdef RUNTIME
    return (COMClock() % 17) >= 14;                                                 // The runtime draws whole frames.
    #else
    int line = vdp.beamLine - VDPTopBorder();
    return line < 0 || line >= VDPActiveLines();
    #endif
}

/**
 * @brief      Read a status register, with its side effects.
 *
 * @param[in]  reg   Status register 0-9
 *
 * @return     Its value
 */
static uint8_t _VDPReadStatusRegister(int reg) {
    uint8_t v = 0xFF;
    uint32_t save;
    switch(reg) {
        case 0:                                                                     // F, 5S and C are cleared by reading.
            save = VDP_LOCK();
            v = vdp.status[0];
            vdp.status[0] &= 0x1F;
            VDP_UNLOCK(save);
            break;
        case 1:                                                                     // FH is cleared by reading. ID is 0 (V9938)
            save = VDP_LOCK();
            v = vdp.status[1];
            vdp.status[1] = 0;
            VDP_UNLOCK(save);
            break;
        case 2:                                                                     // TR VR HR BD 1 1 EO CE
            v = 0x80 | 0x0C |                                                       // Transfers are instant, so TR is always set.
                (_VDPVerticalRetrace() ? 0x40 : 0) |
                (_VDPHorizontalRetrace() ? 0x20 : 0) |
                (vdp.borderDetected ? 0x10 : 0) |
                (vdp.oddField ? 0x02 : 0) |
                (vdp.commandRunning ? 0x01 : 0);
            break;
        case 3:
            v = vdp.status[3];
            break;
        case 4:
            v = 0xFE | vdp.status[4];
            break;
        case 5:                                                                     // Reading S#5 clears S#3 to S#6.
            save = VDP_LOCK();
            v = vdp.status[5];
            vdp.status[3] = vdp.status[4] = vdp.status[5] = vdp.status[6] = 0;
            VDP_UNLOCK(save);
            break;
        case 6:
            v = 0xFC | vdp.status[6];
            break;
        case 7:                                                                     // Colour register ; reading moves LMCM on.
            v = vdp.status[7];
            VDPCommandStatus7Read();
            break;
        case 8:
            v = vdp.status[8];
            break;
        case 9:                                                                     // Reading S#9 clears BD.
            v = 0xFE | vdp.status[9];
            vdp.borderDetected = false;
            break;
    }
    return v;
}

/**
 * @brief      Read from a port.
 *
 * @param[in]  port  Port number 0-3 ; only 0 (VRAM) and 1 (status) can be read.
 *
 * @return     Value read
 */
uint8_t VDPReadPort(int port) {
    uint8_t v = 0xFF;
    switch(port & 3) {
        case VDP_PORT_DATA:                                                         // VRAM : return the byte read ahead.
            vdp.controlLatched = false;
            v = vdp.readAhead;
            vdp.readAhead = vdpVRAM[vdp.address];
            _VDPIncrementAddress();
            break;
        case VDP_PORT_CONTROL:                                                      // Status register R#15.
            vdp.controlLatched = false;
            v = _VDPReadStatusRegister(vdp.reg[15] & 0x0F);
            break;
    }
    return v;
}

/**
 * @brief      Read a status register and set R#15 back to 0.
 */
uint8_t VDPReadStatus(int reg) {
    VDPWriteRegister(15,reg);
    uint8_t v = VDPReadPort(VDP_PORT_CONTROL);
    VDPWriteRegister(15,0);
    return v;
}

/**
 * @return     true if the INT line is asserted : vertical (F with IE0) or line (FH with IE1)
 */
bool VDPInterrupt(void) {
    return ((vdp.status[0] & S0_F) && (vdp.reg[1] & R1_IE0)) ||
           ((vdp.status[1] & S1_FH) && (vdp.reg[0] & R0_IE1));
}
