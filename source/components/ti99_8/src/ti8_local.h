// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_local.h
//      Purpose :   The TI-99/8 machine : shared between its source files.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "ti8_module.h"
#include "tms9995_module.h"
#include "sn76496_module.h"
#include "tms5220_module.h"
#include "storage_module.h"

#define SPEECH_ROM_SIZE (0x8000)
extern const uint8_t *rom0,*rom1,*pascalROM,*speechROM;                             // 8K, 32K, 16K and 32K (ti8_roms.c)

//
//      ti8_memory.c : the logical decoder (VAQUERRO), the SRAM, the mapper (AMIGO) and the
//      physical decoder (MOFETTA). documents/components/memory.md describes it.
//
#define DRAM_SIZE       (0x10000)                                                   // $000000-$00FFFF
#define EXPANSION_SIZE  (0x20000)                                                   // $010000-$02FFFF
#define SRAM_SIZE       (0x800)

enum {                                                                              // The devices ti8_memory.c calls.
    MEMD_SOUND,                                                                     // Write : (logical address,data)
    MEMD_VDP,                                                                       // Address bit 1 : register / status
    MEMD_SPEECH,
    MEMD_GROM_SYSTEM,MEMD_GROM_P0,MEMD_GROM_P8,MEMD_GROM_P3,                       // Address bit 1 : the address port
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
void MEMSetCartridge(const uint8_t *bank,uint8_t *ram);
uint8_t MEMPhysicalPeek(uint32_t pa);                                               // Plain memory only (else $FF).
void MEMPhysicalPoke(uint32_t pa,uint8_t data);                                     // RAM only.                             // The cartridge as plain memory.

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

//
//      ti8_9901.c : the TMS9901 (CRU bits 0-31), the keyboard and the joysticks.
//
typedef struct _T9901State {
    bool clockMode;                                                                 // Bit 0 : 1 the clock mode.
    uint16_t mask;                                                                  // Interrupt masks, bits 1-15.
    uint16_t inputs;                                                                // INT pins active (bit n : INTn).
    bool timerInterrupt;                                                            // The timer has reached 0 (INT3).
    bool intreq;                                                                    // INTREQ, to the CPU's INT1.
    uint16_t clockRegister;                                                         // The timer's period (14 bits), 0 off.
    int32_t decrementer;                                                            // The count.
    int32_t prescale;                                                               // CLKOUT cycles toward the next count.
    uint16_t readRegister;                                                          // The count, latched on going to clock mode.
    uint16_t outputs,isOutput;                                                      // P0-P15 : the latch, which are outputs.
} T9901STATE;

extern T9901STATE t9901;

void T9901Reset(void);
void T9901SetInput(int n,bool active);                                              // INTn (true : active).
void T9901Clock(int cycles);                                                        // Run the timer.
void T9901Write(int bit,bool value);                                                // CRU bits 0-31.
bool T9901Read(int bit);
void T9901ScanKeyboard(void);                                                       // Read the keys (once a frame).
void T9901ForceKeys(int column,uint16_t bits);                                      // Hold keys down (typing).
bool T9901FindKey(char ch,int *column,int *bit,bool *shift);                        // The key that types ch.

//
//      ti8_grom.c : the GROM libraries, and VAQUERRO's dead times.
//
enum { GROM_SYSTEM,GROM_P0,GROM_P8,GROM_P3,GROM_LIBRARIES };

typedef struct _GROMLibrary {
    const uint8_t *data[8];                                                         // GROMs 0-7, NULL : none,
    uint16_t size[8];                                                               // 6K (real) or 8K.
    int count;
    uint16_t address;                                                               // The address (one past the buffer's).
    uint8_t buffer;                                                                 // The byte fetched.
    bool writeLow,readLow;                                                          // The address port's next byte is the low.
} GROMLIBRARY;

extern GROMLIBRARY gromLibrary[GROM_LIBRARIES];
extern const uint8_t *gromSystem,*gromP0,*gromP8,*gromP3;                            // 3, 8, 8 and 3 of 6K

void GROMInitialise(void);
void GROMReset(void);
void GROMSet(int library,int n,const uint8_t *data,uint16_t size);                  // A cartridge's GROM (3-7).
uint8_t GROMRead(int library,uint16_t port);
void GROMWrite(int library,uint16_t port,uint8_t data);
void VAQGROMWait(void);                                                             // Before a GROM / VDP access.
void VAQVDPWait(void);

//
//      ti8_video.c : the VDP on the machine ; ti8_display.c : its picture ; ti8_sound.c : the sound.
//
void VIDInitialise(void);
void VIDReset(void);
void VIDEndLine(int line,bool draw);                                                // The beam has done line n
uint8_t VIDGetRegister(int n);
int VIDScreenText(int row,char *text);                                              // A row of the screen (typing, and tests)
void VIDDrawLine(int line,bool draw);                                               // Keep it, for the display
void AUDReset(void);
void AUDRun(int cycles);                                                            // Make the samples for so many cycles

//
//      ti8_speech.c : the built in speech (the library's TMS5220, the speech ROM).
//
void SPCInitialise(int linesPerSecond);
void SPCSetLines(int linesPerSecond);
void SPCReset(void);
void SPCEndLine(void);

//
//      ti8_hexbus.c : OSO, and the messages on the Hexbus.
//
void HEXInitialise(void);
void HEXReset(void);

typedef struct _HexMessage {                                                        // A Hexbus message.
    uint8_t device,command,lun;
    uint16_t record,bufferLength,dataLength;
    const uint8_t *data;
} HEXMESSAGE;

//
//      ti8_drive.c : the disk drives on the Hexbus (devices 100-104).
//
void DRVInitialise(void);
void DRVReset(void);
int DRVMessage(const HEXMESSAGE *m,uint8_t *reply,uint16_t *length);                // The status byte, -1 : not a drive.

//
//      ti8_image.c : files on a drive's disk image, ti99_8/dskN.dsk, as TIFILES files.
//
bool IMGIsThere(int drive);
uint8_t *IMGRead(int drive,const char *name,int32_t *size);
bool IMGWrite(int drive,const char *name,const uint8_t *data,int32_t size);
bool IMGDelete(int drive,const char *name);
bool IMGEntry(int drive,int n,char *name,uint8_t *header);                          // name : 11, header : 128 bytes.

//
//      ti8_cartridge.c : .ti8 cartridges (documents/components/cartridge.md).
//
void CARTInitialise(void);
void CARTReset(void);
void CARTRemove(void);
const char *CARTLoad(const char *fileName);                                         // NULL, or why it did not load.
const char *CARTCheckHeader(const uint8_t *h,int32_t fileSize,char *titleOut);
const char *CARTTitle(void);
bool CARTIsIn(void);

//
//      ti8_cpu.c
//
int TI8Execute(int cycles);                                                         // At least so many, or one instruction : how many
extern uint16_t ti8Trace[64];                                                       // The last 64 instructions' addresses,
extern uint32_t ti8TraceNext;                                                       // and where the next goes
//
//      ti8_typing.c : text typed, and a choice from the menu made.
//
void TYPReset(void);
void TYPFrame(void);
//
//      Tests (ti8_testing.c, the PC only). ti8Testing is set if every instruction is written.
//
#ifdef RUNTIME
extern bool ti8Testing;
bool TI8TestIsRecording(void);                                                      // -sound
void TI8TestSample(int16_t sample);
void TI8TestInstruction(void);                                                      // Before each
#endif
