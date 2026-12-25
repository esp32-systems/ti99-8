// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_memory.c
//      Purpose :   The TI-99/8's memory : the logical decoder (VAQUERRO), the SRAM, the
//                  mapper (AMIGO) and the physical decoder (MOFETTA).
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From the Mapper Specifications, the Armadillo Product Specifications and MAME's
//      998board.cpp (read, not copied). documents/components/memory.md says what is done and why.
//
//      A logical access is decoded in this order :
//
//          The mapper port         $8810 (4A mode) / $F870 (native), address & $FFF1.
//          The SRAM                $8000-$87FF / $F000-$F7FF, but a sound write ($8400 /
//                                  $F800) goes to the sound chip.
//          VAQUERRO's devices      ROM0 (4A mode, reads only, $0000-$1FFF), the VDP, the
//                                  speech, the GROMs : each answers reads, writes or both,
//                                  as MAME has it ; the GROM libraries at $F840-$F86F
//                                  when PTGEN* is 0, in both modes.
//          Anything else           Through the mapper, to the physical decoder.
//
//      A physical access takes one more CLKOUT cycle (the Mapper Specifications 3.1.2.1 :
//      a PAS cycle is three clocks, not two).
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "ti8_local.h"

MEMORYSTATE mem;

const uint8_t *memReadPage[16];
uint8_t *memWritePage[16];
uint8_t memReadWaits[16],memWriteWaits[16];

#define PAS_WAITS       (1)                                                         // A physical access's extra cycle.
#define MAP_WAITS       (64)                                                        // CPU held for a map load / save.
#define MAPPER_PORT     (mem.crus ? 0x8810 : 0xF870)                                // The mapper (address & $FFF1).

#define PROT_W          (0x80)                                                      // The protect bits, as the violation
#define PROT_X          (0x40)                                                      // flags and the top byte of a map
#define PROT_R          (0x20)                                                      // register.

static MEMREAD deviceRead[MEMD_COUNT];
static MEMWRITE deviceWrite[MEMD_COUNT];
static bool peeking = false;                                                        // MEMPeek : no side effects.

static uint8_t _NoRead(uint16_t address) { return 0; }
static void _NoWrite(uint16_t address,uint8_t data) { }

/**
 * @brief      A device for memory to call (NULL : none, reads 0).
 */
void MEMSetDevice(int device,MEMREAD read,MEMWRITE write) {
    deviceRead[device] = (read != NULL) ? read : _NoRead;
    deviceWrite[device] = (write != NULL) ? write : _NoWrite;
}

// *******************************************************************************************
//
//                              The physical address space
//
// *******************************************************************************************

static const uint8_t *cartridgeBank = NULL;                                          // The cartridge's ROM bank (8K),
static uint8_t *cartridgeRAM = NULL;                                                // its RAM at $7000 (4K) : or NULL.

/**
 * @brief      Where a physical address is plain memory : its byte, or NULL.
 *
 * @param      writing  Writing (ROM is not writable).
 */
static uint8_t *_PhysicalMemory(uint32_t pa,bool writing) {
    uint32_t prefix = pa >> 16;
    if (prefix == 0x00) return mem.dram + pa;                                       // DRAM
    if (prefix <= 0x02) return mem.expansion ? mem.dram + pa : NULL;                // Expansion RAM
    if (writing && (prefix != 0xFF || (pa & 0xF000) != 0x7000)) return NULL;       // ROM (but the cartridge's RAM).
    if (prefix == 0xF0) return (pa & 0xC000) == 0 ? (uint8_t *)pascalROM + (pa & 0x3FFF) : NULL;
    if (prefix != 0xFF) return NULL;
    uint32_t offset = pa & 0xFFFF;
    switch (offset & 0xE000) {
        case 0x4000:                                                                // The DSR space
            if (mem.hexbus) return ((offset & 0x1FF0) == 0x1FF0) ? NULL : (uint8_t *)rom1 + 0x6000 + (offset & 0x1FFF);
            if (mem.internalDSR) return (uint8_t *)rom1 + 0x4000 + (offset & 0x1FFF);
            return NULL;                                                            // (The PEB's cards.)
        case 0x6000:                                                                // The cartridge : its bank,
            if (offset >= 0x7000 && cartridgeRAM != NULL) return cartridgeRAM + (offset & 0x0FFF);   // its RAM.
            return (writing || cartridgeBank == NULL) ? NULL : (uint8_t *)cartridgeBank + (offset & 0x1FFF);
        case 0xA000:                                                                // ROM1 $0000-$3FFF
        case 0xC000:
            return (uint8_t *)rom1 + offset - 0xA000;
    }
    return NULL;
}

/**
 * @brief      A physical read.
 */
static uint8_t _PhysicalRead(uint32_t pa) {
    uint8_t *p = _PhysicalMemory(pa,false);
    if (p != NULL) return *p;
    if ((pa >> 16) == 0xFF) {
        uint32_t offset = pa & 0xFFFF;
        if (mem.hexbus && (offset & 0xFFF0) == 0x5FF0)                              // OSO, $FF5FF0-$FF5FFF
            return peeking ? 0 : deviceRead[MEMD_OSO]((offset >> 1) & 7);
        if (offset >= 0x6000 && offset < 0xA000)                                    // The cartridge, $FF6000-$FF9FFF
            return peeking ? 0 : deviceRead[MEMD_CARTRIDGE](offset - 0x6000);
    }
    return 0;                                                                       // Nothing there.
}

/**
 * @brief      A physical write.
 */
static void _PhysicalWrite(uint32_t pa,uint8_t data) {
    uint8_t *p = _PhysicalMemory(pa,true);
    if (p != NULL) { *p = data;return; }
    if ((pa >> 16) == 0xFF) {
        uint32_t offset = pa & 0xFFFF;
        if (mem.hexbus && (offset & 0xFFF0) == 0x5FF0) { deviceWrite[MEMD_OSO]((offset >> 1) & 7,data);return; }
        if (offset >= 0x6000 && offset < 0xA000) deviceWrite[MEMD_CARTRIDGE](offset - 0x6000,data);
    }
}

// *******************************************************************************************
//
//                                     The mapper
//
// *******************************************************************************************

/**
 * @brief      The physical address of a logical one (through the mapper).
 */
uint32_t MEMPhysical(uint16_t address) {
    return ((address & 0x0FFF) + mem.map[address >> 12]) & 0xFFFFFF;
}

/**
 * @brief      The page tables : which pages are plain memory, and their wait states.
 */
static void _UpdatePages(void) {
    mem.protectPages = 0;
    for (int page = 0;page < 16;page++) {
        uint32_t reg = mem.map[page];
        uint8_t protect = (uint8_t)(reg >> 24);
        if (protect & (PROT_X | PROT_R)) mem.protectPages |= (1 << page);
        uint32_t pa = reg & 0xFFFFFF;                                               // A 4K block (it need not be aligned)
        uint32_t last = (pa + 0xFFF) & 0xFFFFFF;                                    // is plain memory if it all is,
        const uint8_t *r = _PhysicalMemory(pa,false);                               // in one piece.
        uint8_t *w = _PhysicalMemory(pa,true);
        if (r != NULL && _PhysicalMemory(last,false) != r + 0xFFF) r = NULL;
        if (w != NULL && _PhysicalMemory(last,true) != w + 0xFFF) w = NULL;
        if (protect & PROT_R) r = NULL;                                             // Protected : checked the slow way.
        if (protect & PROT_W) w = NULL;
        memReadPage[page] = r;memWritePage[page] = w;
        memReadWaits[page] = memWriteWaits[page] = PAS_WAITS;
    }
    if (mem.crus) {                                                                 // 4A mode : ROM0, reads only,
        memReadPage[0] = rom0;memReadPage[1] = rom0 + 0x1000;                       // no mapper.
        memReadWaits[0] = memReadWaits[1] = 0;
        memReadPage[8] = memReadPage[9] = NULL;                                     // SRAM and the devices.
        memWritePage[8] = memWritePage[9] = NULL;
    } else {
        memReadPage[15] = NULL;memWritePage[15] = NULL;                             // SRAM and the devices.
    }
    if (mem.ptgen) { memReadPage[15] = NULL;memWritePage[15] = NULL; }              // The GROM libraries.
}

/**
 * @brief      A physical address's byte, if it is plain memory (else $FF) : control.py's PPEEK.
 */
uint8_t MEMPhysicalPeek(uint32_t pa) {
    uint8_t *p = _PhysicalMemory(pa & 0xFFFFFF,false);
    return p == NULL ? 0xFF : *p;
}

/**
 * @brief      Write a physical address's byte, if it is RAM : control.py's PPOKE.
 */
void MEMPhysicalPoke(uint32_t pa,uint8_t data) {
    uint8_t *p = _PhysicalMemory(pa & 0xFFFFFF,true);
    if (p != NULL) *p = data;
}

/**
 * @brief      The cartridge's ROM bank (8K, at $FF6000) and its RAM (4K, at $FF7000), as
 *             plain memory : NULL for none (the MEMD_CARTRIDGE device then answers).
 */
void MEMSetCartridge(const uint8_t *bank,uint8_t *ram) {
    cartridgeBank = bank;cartridgeRAM = ram;
    _UpdatePages();
}

/**
 * @brief      A byte written to the mapper port : load or save a map file.
 */
static void _MapperCommand(uint8_t command) {
    if ((command & 0xF0) != 0) return;                                              // Not a command.
    uint8_t *file = mem.sram + (command & 0x0E) * 0x20;                             // 8 files of $40 bytes.
    for (int i = 0;i < 16;i++) {
        if (command & 1) {                                                          // Load.
            mem.map[i] = ((uint32_t)file[0] << 24) | ((uint32_t)file[1] << 16) | ((uint32_t)file[2] << 8) | file[3];
        } else {                                                                    // Save.
            file[0] = mem.map[i] >> 24;file[1] = mem.map[i] >> 16;file[2] = mem.map[i] >> 8;file[3] = mem.map[i];
        }
        file += 4;
    }
    tms9995.waitCycles += MAP_WAITS;                                                // The CPU is held for the burst.
    if (command & 1) _UpdatePages();
}

/**
 * @brief      A protection violation : the flag stays until the port is read.
 */
static void _Violation(uint8_t flag) {
    if (!peeking) mem.violations |= flag;
}

// *******************************************************************************************
//
//                                The logical address space
//
// *******************************************************************************************

/**
 * @brief      A device of VAQUERRO's, for a read or a write : MEMD_..., or -1.
 */
static int _LogicalDevice(uint16_t address,bool reading) {
    uint16_t port = address & 0xFFF1;
    if (mem.crus) {
        switch (port) {
            case 0x8800: return reading ? MEMD_VDP : -1;
            case 0x8C00: return reading ? -1 : MEMD_VDP;
            case 0x9000: return reading ? MEMD_SPEECH : -1;
            case 0x9400: return reading ? -1 : MEMD_SPEECH;
            case 0x9800: return reading ? MEMD_GROM_SYSTEM : -1;
            case 0x9C00: return reading ? -1 : MEMD_GROM_SYSTEM;
        }
    } else {
        switch (port) {
            case 0xF810: return MEMD_VDP;
            case 0xF820: return MEMD_SPEECH;
            case 0xF830: return MEMD_GROM_SYSTEM;
        }
    }
    if (mem.ptgen) {
        if (port == 0xF840) return MEMD_GROM_P0;
        if (port == 0xF850) return MEMD_GROM_P8;
        if (port == 0xF860) return MEMD_GROM_P3;
    }
    return -1;
}

/**
 * @brief      A read that goes through the mapper (not to a logical device or memory).
 */
static bool _IsPhysicalRead(uint16_t address) {
    uint16_t sram = mem.crus ? 0x8000 : 0xF000;
    if ((address & 0xFFF1) == MAPPER_PORT || (address & 0xF800) == sram) return false;
    if (mem.crus && address < 0x2000) return false;
    return _LogicalDevice(address,true) < 0;
}

/**
 * @brief      A byte read the slow way.
 */
uint8_t MEMRead(uint16_t address) {
    uint16_t sram = mem.crus ? 0x8000 : 0xF000;
    if ((address & 0xFFF1) == MAPPER_PORT) {                                       // The mapper : the violations, cleared.
        uint8_t v = mem.violations;
        if (!peeking) mem.violations = 0;
        return v;
    }
    if ((address & 0xF800) == sram) return mem.sram[address & 0x7FF];               // SRAM (sound is write only).
    if (mem.crus && address < 0x2000) return rom0[address];                         // ROM0
    int device = _LogicalDevice(address,true);
    if (device >= 0) return peeking ? 0 : deviceRead[device](address);
    uint32_t reg = mem.map[address >> 12];                                          // Through the mapper.
    if (!peeking) tms9995.waitCycles += PAS_WAITS;
    if ((reg & (PROT_R << 24)) &&                                                   // Read protect : not the instruction's
            (uint16_t)(address - mem.instructionPC) >= 6) _Violation(PROT_R);       // own words (its fetches).
    return _PhysicalRead(((address & 0x0FFF) + reg) & 0xFFFFFF);
}

/**
 * @brief      A byte written the slow way.
 */
void MEMWrite(uint16_t address,uint8_t data) {
    uint16_t sram = mem.crus ? 0x8000 : 0xF000;
    if ((address & 0xFFF1) == MAPPER_PORT) { _MapperCommand(data);return; }        // The mapper.
    if ((address & 0xFFF1) == (mem.crus ? 0x8400 : 0xF800)) {                       // Sound, before the SRAM.
        deviceWrite[MEMD_SOUND](address,data);return;
    }
    if ((address & 0xF800) == sram) { mem.sram[address & 0x7FF] = data;return; }    // SRAM
    int device = _LogicalDevice(address,false);
    if (device >= 0) { deviceWrite[device](address,data);return; }
    uint32_t reg = mem.map[address >> 12];                                          // Through the mapper.
    tms9995.waitCycles += PAS_WAITS;
    if (reg & (PROT_W << 24)) { _Violation(PROT_W);return; }                        // Write protect : not written.
    _PhysicalWrite(((address & 0x0FFF) + reg) & 0xFFFFFF,data);
}

/**
 * @brief      A byte as the CPU would read it, with no side effects (the debugger).
 */
uint8_t MEMPeek(uint16_t address) {
    peeking = true;
    uint32_t waits = tms9995.waitCycles;
    uint8_t v = MEMRead(address);
    tms9995.waitCycles = waits;
    peeking = false;
    return v;
}

// *******************************************************************************************
//
//                                 Control : CRU, reset
//
// *******************************************************************************************

/**
 * @brief      A CRU output bit : the ones memory decodes. Bit is the 15 bit CRU address
 *             (the software address / 2).
 *
 *             20, 21       The 9901's P4 (CRUS) and P5 (PTGEN*). Until the 9901 is
 *                          written (stage 5), its output bits are taken here.
 *             $1700        The Hexbus : ROM1 $6000-$7FFF and OSO at $FF4000.
 *             $2700        The internal DSR : ROM1 $4000-$5FFF at $FF4000.
 *             $2702        Reset (MAME : any odd bit of the $2700 card).
 */
void MEMCRUWrite(uint16_t bit,bool value) {
    if (bit == 20) mem.crus = value;
    else if (bit == 21) mem.ptgen = !value;
    else if ((bit & 0xFF80) == (0x2700 >> 1)) {
        if (bit & 1) { mem.resetRequest = true;return; }
        mem.internalDSR = value;
    }
    else if ((bit & 0xFF80) == (0x1700 >> 1)) mem.hexbus = value;
    else return;
    _UpdatePages();
}

/**
 * @brief      Checked before each instruction (CPU_TRAP) when MEMTrapNeeded() : execute
 *             protection, the instruction's address (for read protection), and the reset
 *             CRU $2702 asked for.
 *
 * @return     true if it did something instead of the instruction.
 */
bool MEMTrap(uint16_t pc) {
    mem.instructionPC = pc;
    if (mem.resetRequest) {
        const uint64_t now = tms9995.totalCycles;                                   // (Time goes on.)
        MEMReset(false);
        CPUReset();
        tms9995.totalCycles = now;
        return true;
    }
    if ((mem.map[pc >> 12] & (PROT_X << 24)) && _IsPhysicalRead(pc)) _Violation(PROT_X);
    return false;
}

/**
 * @brief      A protection violation is waiting to be read (it pulls the 9901's INT1).
 */
bool MEMViolation(void) {
    return mem.violations != 0;
}

/**
 * @brief      The expansion RAM ($010000-$02FFFF) is fitted, or not.
 */
void MEMSetExpansion(bool fitted) {
    mem.expansion = fitted;
    _UpdatePages();
}

/**
 * @brief      Reset : the 9901's outputs go high (4A mode, the GROM libraries off), the
 *             DSRs off. The map is kept : the ROM loads its own. Power on also clears the
 *             memory and the map (it is not set by hardware : Mapper Specifications 3.15).
 */
void MEMReset(bool powerOn) {
    if (powerOn) {
        memset(mem.dram,0,sizeof(mem.dram));
        memset(mem.sram,0,sizeof(mem.sram));
        memset(mem.map,0,sizeof(mem.map));
        for (int i = 0;i < MEMD_COUNT;i++) if (deviceRead[i] == NULL) MEMSetDevice(i,NULL,NULL);
    }
    mem.crus = true;mem.ptgen = false;
    mem.internalDSR = mem.hexbus = false;
    mem.violations = 0;mem.resetRequest = false;
    _UpdatePages();
}
