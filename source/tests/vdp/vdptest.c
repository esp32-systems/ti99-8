// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vdptest.c
//      Purpose :   Checks of the TI-99/8's video chip on the host.
//      Date :      28th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is a TMS9118 (or 9129). It has one place for an address and a register's value, as the TMS9918A has, so writing
//      a register moves the address. But in Graphics II the TMS9918A's register 3 masks the patterns, and here it doesn't :
//      only the colours.
//

#include <stdio.h>
#include <stdlib.h>
#include "common_module.h"
#include "vdp_module.h"

static int checks = 0,failures = 0;

uint32_t COMClock(void) { return 0; }                                               // The machine isn't here.
void COMError(char *msg,int line,char *fileName) { printf("FAIL %s\n",msg);exit(1); }

static void _Check(const char *name,bool ok) {
    checks++;
    if (!ok) { failures++;printf("FAIL %s\n",name); }
}

static void _Control(int first,int second) { VDPWritePort(VDP_PORT_CONTROL,first);VDPWritePort(VDP_PORT_CONTROL,second); }
static void _Register(int r,int value) { _Control(value,0x80 | r); }

static void _Fill(int address,uint8_t data,int count) {
    _Control(address & 0xFF,0x40 | (address >> 8));
    while (count-- > 0) VDPWritePort(VDP_PORT_DATA,data);
}

static uint8_t _Read(int address) {
    _Control(address & 0xFF,address >> 8);
    return VDPReadPort(VDP_PORT_DATA);
}

int main(void) {
    VDPReset();
    _Control(0x34,0x52);_Register(7,1);VDPWritePort(VDP_PORT_DATA,0x99);            // $1234, then R7 = 1 makes it $0701
    _Check("writing a register moves the address",_Read(0x0701) == 0x99 && _Read(0x1234) == 0);
    _Control(0x34,0x52);VDPWritePort(VDP_PORT_CONTROL,0x56);                        // Only the first byte : $1256
    VDPWritePort(VDP_PORT_DATA,0x77);
    _Check("the first byte is the address's low part at once",_Read(0x1256) == 0x77 && _Read(0x1234) == 0);

    static const uint8_t registers[8] = { 2,0xC0,6,0x80,0,0x36,7,1 };               // Graphics II, with R3's mask at its least
    for (int r = 0;r < 8;r++) _Register(r,registers[r]);
    _Fill(0x1800,0,768);_Fill(0x1800,8,1);_Fill(0x1B00,0xD0,1);                     // Character 8, and no sprites
    _Fill(0x0000,0xFF,8);_Fill(0x0040,0x00,8);                                      // Character 0 is all ink, and 8 all paper
    _Fill(0x2000,0x64,8);_Fill(0x2040,0x23,8);                                      // 0's colours, and 8's
    static uint8_t pixels[VDP_LINE_MAX];
    const int width = VDPRenderLine(24,pixels);                                     // The picture's first line, after 32 of border
    _Check("a line is 320 pixels",width == 320);
    _Check("register 3 masks the colours, and not the patterns",pixels[32] == 4);

    printf("%d checks, %d failed\n",checks,failures);
    return failures ? 1 : 0;
}
