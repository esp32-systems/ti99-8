// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vdp_module_local.h
//      Purpose :   V9958 emulation internals.
//      Date :      6th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

//
//      Screen modes, from the mode bits M5 M4 M3 M2 M1.
//
typedef enum _VDPScreenMode {
    VM_GRAPHIC1 = 0x00,VM_TEXT1 = 0x01,VM_MULTICOLOUR = 0x02,VM_GRAPHIC2 = 0x04,
    VM_GRAPHIC3 = 0x08,VM_TEXT2 = 0x09,VM_GRAPHIC4 = 0x0C,VM_GRAPHIC5 = 0x10,
    VM_GRAPHIC6 = 0x14,VM_GRAPHIC7 = 0x1C
} VDPSCREENMODE;

//
//      Command engine state, for the commands that transfer data to or from the CPU.
//
typedef struct _VDPCommand {
    int command;                                                                    // Command running (HMMC, LMMC, LMCM), 0 if none.
    int logic;                                                                      // Logical operation.
    int x,y;                                                                        // Current position.
    int startX;                                                                     // X at the start of a row.
    int width;                                                                      // Screen width in dots/bytes
    int rowCount;                                                                   // Dots/bytes in a row.
    int countX,countY;                                                              // Dots/bytes left in the row, rows left.
    int stepX,stepY;                                                                // +1 or -1.
    bool pending;                                                                   // R#44 written (or S#7 read) since the last transfer.
} VDPCOMMAND;

//
//      The whole of the VDP's state.
//
typedef struct _VDPState {
    uint8_t reg[64];                                                                // Control registers R#0..R#46 (rest unused)
    uint8_t status[10];                                                             // Status registers S#0..S#9 (S#2 is made on reading)
    uint8_t palette[16][2];                                                         // Palette : 0RRR0BBB, 00000GGG
    uint32_t address;                                                               // VRAM address (17 bits)
    uint8_t readAhead;                                                              // Byte read ahead for port 0.
    bool controlLatched;                                                            // First byte written to port 1
    uint8_t controlLatch;
    bool paletteLatched;                                                            // First byte written to port 2
    uint8_t paletteLatch;
    VDPCOMMAND cmd;                                                                 // Command transferring to/from the CPU.
    bool commandRunning;                                                            // CE flag.
    bool borderDetected;                                                            // BD flag.
    bool blinkOn;                                                                   // Blink state (TEXT2 colours, G4-G7 even page)
    int blinkCounter;                                                               // Frames left in this blink state.
    bool oddField;                                                                  // Interlace field.
    int beamLine;                                                                   // Last line scanned out (0-239)
    uint64_t beamTime;                                                              // When it started (us, board only)
    uint32_t colourVersion;                                                         // Bumped when colours change.
} VDPSTATE;

extern VDPSTATE vdp;
extern uint8_t *vdpVRAM;                                                            // VDP_VRAM_SIZE bytes (on the heap)

//
//      Status bits that the display sets and the CPU clears are protected by a spin
//      lock on the board, as they are changed by both cores.
//
#ifdef RUNTIME
#define VDP_LOCK()      (0)
#define VDP_UNLOCK(s)   { (void)(s); }
#else
#include "freertos/FreeRTOS.h"
extern portMUX_TYPE vdpLock;
#define VDP_LOCK()      ({ portENTER_CRITICAL_SAFE(&vdpLock);0; })
#define VDP_UNLOCK(s)   { (void)(s);portEXIT_CRITICAL_SAFE(&vdpLock); }
#endif

//
//      Register bits
//
#define R0_IE1          (0x10)
#define R1_BL           (0x40)
#define R1_IE0          (0x20)
#define R1_SI           (0x02)
#define R1_MAG          (0x01)
#define R8_TP           (0x20)
#define R8_SPD          (0x02)
#define R9_LN           (0x80)
#define R9_IL           (0x08)
#define R9_EO           (0x04)
#define R25_YAE         (0x10)
#define R25_YJK         (0x08)
#define R25_MSK         (0x02)
#define R25_SP2         (0x01)

#define S0_F            (0x80)
#define S0_5S           (0x40)
#define S0_C            (0x20)
#define S1_FH           (0x01)

VDPSCREENMODE VDPGetScreenMode(void);
int VDPActiveLines(void);
int VDPTopBorder(void);
void VDPRegisterWritten(int reg,uint8_t value);

void VDPCommandStart(uint8_t value);
void VDPCommandColourWritten(uint8_t value);
void VDPCommandStatus7Read(void);
