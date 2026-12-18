// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      hexbus.c
//      Purpose :   OSO, the Hexbus interface, with nothing on the bus : enough for the
//                  ROM to find no devices. The drive comes in stage 12.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The registers (ROM1's Hexbus DSR, rom-source/rom1/hexbus.asm) : read $5FF8 the data
//      read, $5FFA the status, $5FFC the control, $5FFE the transmit ; write $5FF8 the
//      transmit, $5FFA the control. Status bits (TI's bit 0 is $80) : HSKWT $80 a byte
//      written and taken, HSKRD $40 a byte read, BAVIAS $20, BAVAIS $10 (these four
//      cleared by reading the status), SBAV $08, WBUSY $04, RBUSY $02, SHSK $01.
//
//      With no device, the bus's lines are pulled up : a byte written goes at once (HSKWT),
//      and no device ever answers (no HSKRD) : the DSR's time outs say so.
//
// *******************************************************************************************
// *******************************************************************************************

#include "machine.h"

#define HSKWT       (0x80)

static uint8_t status,control,transmit;

static uint8_t _Read(uint16_t reg) {
    switch (reg) {
        case 4: return 0xFF;                                                        // Data : the bus is pulled up.
        case 5: { uint8_t s = status;status &= 0x0F;return s; }                     // Status : bits 0-3 cleared.
        case 6: return control;
        case 7: return transmit;
    }
    return 0;
}

static void _Write(uint16_t reg,uint8_t data) {
    switch (reg) {
        case 4: transmit = data;status |= HSKWT;break;                              // Sent, and taken.
        case 5: control = data;break;
    }
}

void HEXInitialise(void) {
    MEMSetDevice(MEMD_OSO,_Read,_Write);
}

void HEXReset(void) {
    status = control = transmit = 0;
}
