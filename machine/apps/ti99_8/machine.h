// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      machine.h
//      Purpose :   The TI-99/8 machine : shared between its source files.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "ti99_8.h"

#define CPU_CLOCK_HZ    (10738635 / 4)                                              // CLKOUT : the crystal / 4.
#define CPU_CLOCK_KHZ   ((CPU_CLOCK_HZ + 500) / 1000)

extern const uint8_t rom0[8192];                                                    // roms.c (scripts/makeroms.py)
extern const uint8_t rom1[32768];
extern const uint8_t pascalROM[16384];

//
//      memory.c : the logical decoder (VAQUERRO), the SRAM, the mapper (AMIGO) and the
//      physical decoder (MOFETTA). documents/memory.md describes it.
//
#define DRAM_SIZE       (0x10000)                                                   // $000000-$00FFFF
#define EXPANSION_SIZE  (0x20000)                                                   // $010000-$02FFFF
#define SRAM_SIZE       (0x800)

enum {                                                                              // The devices memory.c calls.
    MEMD_SOUND,                                                                     // Write : (logical address,data)
    MEMD_VDP,                                                                       // Address bit 1 : register / status
    MEMD_SPEECH,
    MEMD_GROM_SYSTEM,MEMD_GROM_TTS,MEMD_GROM_P8,MEMD_GROM_P3,                       // Address bit 1 : the address port
    MEMD_OSO,                                                                       // The Hexbus : register 0-7
    MEMD_CARTRIDGE,                                                                 // Offset $0000-$3FFF ($FF6000-$FF9FFF)
    MEMD_COUNT
};

typedef uint8_t (*MEMREAD)(uint16_t address);
typedef void (*MEMWRITE)(uint16_t address,uint8_t data);

typedef struct _MemoryState {
    uint8_t dram[DRAM_SIZE + EXPANSION_SIZE];                                       // DRAM, then the expansion RAM.
    uint8_t sram[SRAM_SIZE];
    uint32_t map[16];                                                               // Mapper : bits 31-29 W X R, 23-0 base.
    uint8_t violations;                                                             // Protection violations : $80 W $40 X $20 R.
    bool crus;                                                                      // 9901 P4 : 1 4A mode, 0 native.
    bool ptgen;                                                                     // 9901 P5 (PTGEN*) is 0 : the GROM libraries.
    bool internalDSR;                                                               // CRU $2700 : ROM1 $4000 at $FF4000.
    bool hexbus;                                                                    // CRU $1700 : ROM1 $6000 and OSO.
    bool expansion;                                                                 // The 128K expansion RAM is fitted.
    uint16_t protectPages;                                                          // Pages with X or R protection (bit n).
    uint16_t instructionPC;                                                         // The instruction running (for X and R).
    bool resetRequest;                                                              // CRU $2702 : reset at the next instruction.
} MEMORYSTATE;

extern MEMORYSTATE mem;

extern const uint8_t *memReadPage[16];                                              // The fast path : a 4K page that is
extern uint8_t *memWritePage[16];                                                   // plain memory, or NULL ;
extern uint8_t memReadWaits[16],memWriteWaits[16];                                  // the wait states each access adds.

void MEMReset(bool powerOn);                                                        // Reset : power on clears the memory.
void MEMSetExpansion(bool fitted);
void MEMSetDevice(int device,MEMREAD read,MEMWRITE write);
uint8_t MEMRead(uint16_t address);                                                  // A byte the slow way.
void MEMWrite(uint16_t address,uint8_t data);
uint8_t MEMPeek(uint16_t address);                                                  // No side effects : the debugger.
void MEMCRUWrite(uint16_t bit,bool value);                                          // The CRU bits memory decodes.
bool MEMTrap(uint16_t pc);                                                          // Before each instruction (CPU_TRAP).
bool MEMViolation(void);                                                            // A violation is pending (9901 INT1).
uint32_t MEMPhysical(uint16_t address);                                             // The physical address of a logical one.

//
//      The CPU's view of memory : a page table for plain memory, else the decoders.
//
static inline uint8_t MEMReadFast(uint16_t a) {
    const uint8_t *p = memReadPage[a >> 12];
    if (p != NULL) { tms9995.waitCycles += memReadWaits[a >> 12];return p[a & 0xFFF]; }
    return MEMRead(a);
}

static inline void MEMWriteFast(uint16_t a,uint8_t d) {
    uint8_t *p = memWritePage[a >> 12];
    if (p != NULL) { tms9995.waitCycles += memWriteWaits[a >> 12];p[a & 0xFFF] = d; }
    else MEMWrite(a,d);
}
