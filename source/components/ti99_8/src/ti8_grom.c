// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_grom.c
//      Purpose :   The GROM libraries : the system GROMs ($9800 / $F830), and behind
//                  PTGEN* the p-System's GROM libraries 0 ($F840), P8 ($F850) and P3 ($F860).
//                  The VAQUERRO dead times for the GROMs and the VDP.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A library is up to 8 GROMs sharing one address (each GROM has its own counter, all
//      kept the same) : GROM n answers $2000 x n - $2000 x n + $1FFF. A GROM holds 6K : its
//      last 2K read the OR of the two 2K before it (a cartridge's may be 8K, all as given). The address goes in a byte at a time,
//      high then low ; after the low byte the GROM fetches that byte, and the address moves
//      on (within the 8K). A data read gives the fetched byte and fetches the next ; the
//      address read gives the high byte then the low of the address (one past the byte
//      that the next data read gives). Address bit 1 is the address port.
//
//      VAQUERRO holds the CPU (NOT READY) when a GROM or VDP access comes before the dead
//      time after the last : 5.6us (15 cycles) for the GROMs, 8us (21.5) for the VDP
//      (Armadillo Product Specifications 3.32.4, 3.32.5).
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "ti8_local.h"

GROMLIBRARY gromLibrary[GROM_LIBRARIES];

#define GROM_DEAD       (15)                                                        // CLKOUT cycles.
#define VDP_DEAD        (22)

static uint64_t gromReady,vdpReady;                                                 // When the next access need not wait.

/**
 * @brief      The CPU's cycle count now (inside the instruction : with the waits so far).
 */
static inline uint64_t _Now(void) {
    return tms9995.totalCycles + tms9995.waitCycles + tms9995.accesses;
}

/**
 * @brief      Wait for a dead time : the access is held until it is over.
 */
static void _DeadTime(uint64_t *ready,int dead) {
    uint64_t now = _Now();
    if (*ready > now + dead) *ready = now;                                          // (From before a reset, when the
    if (now < *ready) { tms9995.waitCycles += (uint32_t)(*ready - now);now = *ready; }   // count went back to 0.)
    *ready = now + dead;
}

void VAQGROMWait(void) { _DeadTime(&gromReady,GROM_DEAD); }
void VAQVDPWait(void) { _DeadTime(&vdpReady,VDP_DEAD); }

/**
 * @brief      A byte in a library.
 */
static uint8_t _GROMByte(GROMLIBRARY *g,uint16_t address) {
    int n = address >> 13,offset = address & 0x1FFF;
    if (n >= g->count || g->data[n] == NULL) return 0;
    const uint8_t *d = g->data[n];
    if (offset < 0x1800 || g->size[n] > 0x1800) return d[offset];                   // 8K : all as given.
    return d[offset - 0x1000] | d[offset - 0x0800];
}

/**
 * @brief      Fetch the byte at the address into the buffer, and move on.
 */
static void _Fetch(GROMLIBRARY *g) {
    g->buffer = _GROMByte(g,g->address);
    g->address = (g->address & 0xE000) | ((g->address + 1) & 0x1FFF);
}

/**
 * @brief      Put the libraries' GROMs in : the system library's 0-2, and the others.
 */
void GROMReset(void) {
    gromReady = vdpReady = 0;                                                       // The CPU's count starts again.
    const struct { const uint8_t *data;int count; } roms[GROM_LIBRARIES] = {
        { gromSystem,3 },{ gromP0,8 },{ gromP8,8 },{ gromP3,3 }
    };
    for (int i = 0;i < GROM_LIBRARIES;i++) {
        GROMLIBRARY *g = &gromLibrary[i];
        const uint8_t *keep[8];                                                     // The cartridge's GROMs stay.
        memcpy(keep,g->data,sizeof(keep));
        uint16_t keepSize[8];
        memcpy(keepSize,g->size,sizeof(keepSize));
        memset(g,0,sizeof(*g));
        for (int n = 0;n < 8;n++) {
            g->data[n] = (n < roms[i].count) ? roms[i].data + 6144 * n : keep[n];
            g->size[n] = (n < roms[i].count) ? 6144 : keepSize[n];
        }
        g->count = 8;
    }
}

/**
 * @brief      Put a GROM in a library (the cartridges' GROMs 3-7) : 6K (a real GROM : the
 *             last 2K the OR of the two before) or 8K (all as given) ; NULL takes it out.
 */
void GROMSet(int library,int n,const uint8_t *data,uint16_t size) {
    gromLibrary[library].data[n & 7] = data;
    gromLibrary[library].size[n & 7] = size;
}

uint8_t GROMRead(int library,uint16_t port) {
    GROMLIBRARY *g = &gromLibrary[library];
    VAQGROMWait();
    g->writeLow = false;
    if (port & 2) {                                                                 // The address : high, then low.
        uint8_t b = g->readLow ? (uint8_t)g->address : (uint8_t)(g->address >> 8);
        g->readLow = !g->readLow;
        return b;
    }
    g->readLow = false;
    uint8_t b = g->buffer;
    _Fetch(g);
    return b;
}

//
//      An enhancement (documents/enhancements.md) : 4A cartridges that read the console's
//      character sets from the 4A's GROM 0 addresses (Atarisoft's : Pac-Man), not through
//      the pointers at >004C - >0050 the 99/8 keeps for them, get garbage on a real 99/8.
//      When code in a cartridge's ROM (>6000 - >7FFF, 4A mode) sets the system GROM's address
//      in one of the 4A's tables, it is moved to the same place in the 99/8's. Some (Ms. Pac-Man)
//      tell the 4A's two consoles apart by the byte at >0017, >96 on the one whose tables are at
//      these addresses : that code reads >96 there.
//
static const struct { uint16_t start,size,pointer; } fontTables[] = {
    { 0x04B4,64 * 8,0x004C },                                                       // 6 x 8, characters 32-95
    { 0x06B4,64 * 7,0x004E },                                                       // 5 x 7, 32-95
    { 0x0874,31 * 7,0x0050 },                                                       // 5 x 7 lower case, 96-126
};

static bool _FromCartridge(void) {
    return mem.crus && tms9995.pc >= 0x6000 && tms9995.pc < 0x8000;
}

static uint16_t _FontAddress(uint16_t address) {
    if (!_FromCartridge()) return address;
    for (unsigned i = 0;i < sizeof(fontTables) / sizeof(fontTables[0]);i++) {
        uint16_t offset = (uint16_t)(address - fontTables[i].start);
        if (offset < fontTables[i].size) {
            GROMLIBRARY *g = &gromLibrary[GROM_SYSTEM];
            uint16_t table = (uint16_t)((_GROMByte(g,fontTables[i].pointer) << 8) | _GROMByte(g,fontTables[i].pointer + 1));
            return (uint16_t)(table + offset);
        }
    }
    return address;
}

void GROMWrite(int library,uint16_t port,uint8_t data) {
    GROMLIBRARY *g = &gromLibrary[library];
    VAQGROMWait();
    g->readLow = false;
    if (port & 2) {                                                                 // The address : high, then low.
        g->address = (uint16_t)((g->address << 8) | data);
        if (g->writeLow && library == GROM_SYSTEM) g->address = _FontAddress(g->address);
        if (g->writeLow) {
            _Fetch(g);
            if (library == GROM_SYSTEM && g->address == 0x0018 && _FromCartridge()) g->buffer = 0x96;
        }
        g->writeLow = !g->writeLow;
        return;
    }
    g->writeLow = false;                                                            // Data : ROM, but the address moves on.
    _Fetch(g);
}

//
//      The handlers ti8_memory.c calls.
//
static uint8_t _ReadSystem(uint16_t a) { return GROMRead(GROM_SYSTEM,a); }
static uint8_t _ReadP0(uint16_t a) { return GROMRead(GROM_P0,a); }
static uint8_t _ReadP8(uint16_t a) { return GROMRead(GROM_P8,a); }
static uint8_t _ReadP3(uint16_t a) { return GROMRead(GROM_P3,a); }
static void _WriteSystem(uint16_t a,uint8_t d) { GROMWrite(GROM_SYSTEM,a,d); }
static void _WriteP0(uint16_t a,uint8_t d) { GROMWrite(GROM_P0,a,d); }
static void _WriteP8(uint16_t a,uint8_t d) { GROMWrite(GROM_P8,a,d); }
static void _WriteP3(uint16_t a,uint8_t d) { GROMWrite(GROM_P3,a,d); }

/**
 * @brief      Give ti8_memory.c the GROM ports.
 */
void GROMInitialise(void) {
    MEMSetDevice(MEMD_GROM_SYSTEM,_ReadSystem,_WriteSystem);
    MEMSetDevice(MEMD_GROM_P0,_ReadP0,_WriteP0);
    MEMSetDevice(MEMD_GROM_P8,_ReadP8,_WriteP8);
    MEMSetDevice(MEMD_GROM_P3,_ReadP3,_WriteP3);
    GROMReset();
}
