// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      memtest.c
//      Purpose :   Checks of the TI-99/8's memory (memory.c) on the host.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ti8_local.h"

//
//      The ROMs : numbers, as only where they are matters.
//
const uint8_t *rom0,*rom1,*pascalROM;

static const uint8_t *_FakeROM(int size,uint32_t seed) {
    uint8_t *rom = malloc(size);
    for (int i = 0;i < size;i++) { seed = seed * 1103515245 + 12345;rom[i] = seed >> 16; }
    return rom;
}

static int checks = 0,failures = 0,resets = 0;

void CPUReset(void) { resets++; }                                                   // The CPU isn't here.

#define CHECK(name,ok)  _Check(name,ok,__LINE__)
static void _Check(const char *name,bool ok,int line) {
    checks++;
    if (!ok) { failures++;printf("FAIL %s (line %d)\n",name,line); }
}

//
//      The devices : record the last access.
//
static int lastDevice;static uint16_t lastAddress;static uint8_t lastData;
#define DEVICE(n)   static uint8_t _R##n(uint16_t a) { lastDevice = n;lastAddress = a;return 0xA0 + n; } \
                    static void _W##n(uint16_t a,uint8_t d) { lastDevice = n;lastAddress = a;lastData = d; }
DEVICE(0) DEVICE(1) DEVICE(2) DEVICE(3) DEVICE(4) DEVICE(5) DEVICE(6) DEVICE(7) DEVICE(8)
static const MEMREAD reads[] = { _R0,_R1,_R2,_R3,_R4,_R5,_R6,_R7,_R8 };
static const MEMWRITE writes[] = { _W0,_W1,_W2,_W3,_W4,_W5,_W6,_W7,_W8 };

static uint8_t Read(uint16_t a) { lastDevice = -1;return MEMReadFast(a); }
static void Write(uint16_t a,uint8_t d) { lastDevice = -1;MEMWriteFast(a,d); }

/**
 * @brief      Put a map into SRAM file f (as the ROM does) and load it, through the CPU's view.
 */
static void LoadMap(int f,const uint32_t *map) {
    uint16_t base = mem.crus ? 0x8000 : 0xF000;
    for (int i = 0;i < 16;i++)
        for (int b = 0;b < 4;b++) Write(base + f * 0x40 + i * 4 + b,(uint8_t)(map[i] >> (24 - 8 * b)));
    Write(base | 0x0810,(uint8_t)(f * 2 + 1));
}

static void PowerOn(bool expansion) {
    for (int i = 0;i < MEMD_COUNT;i++) MEMSetDevice(i,reads[i],writes[i]);
    MEMSetExpansion(expansion);
    MEMReset(true);
}

int main(void) {
    rom0 = _FakeROM(8192,1);rom1 = _FakeROM(32768,2);pascalROM = _FakeROM(16384,3);
    static const uint32_t powerUpMap[16] = {                                        // ROM0 >0C0E's map file 0.
        0xFF0000,0xFF0000,0x000800,0x001800,0xFF4000,0xFF5000,0xFF6000,0xFF7000,
        0xFF0000,0xFF0000,0x002800,0x003800,0x004800,0x005800,0x006800,0x007800 };

    // ---- 4A mode : ROM0, SRAM, the devices ----
    PowerOn(true);
    CHECK("reset : 4A mode, GROM libraries off",mem.crus && !mem.ptgen);
    CHECK("ROM0 at $0000",Read(0x0000) == rom0[0] && Read(0x1FFF) == rom0[0x1FFF]);
    CHECK("ROM0 reads add no wait",(tms9995.waitCycles = 0,Read(0x0D2A),tms9995.waitCycles == 0));
    Write(0x8000,0x12);Write(0x87FF,0x34);Write(0x8300,0x56);
    CHECK("SRAM $8000-$87FF",mem.sram[0] == 0x12 && mem.sram[0x7FF] == 0x34 && Read(0x8300) == 0x56);
    CHECK("SRAM adds no wait",(tms9995.waitCycles = 0,Read(0x8300),Write(0x8302,1),tms9995.waitCycles == 0));
    Write(0x8400,0x9F);
    CHECK("$8400 write : sound",lastDevice == MEMD_SOUND && lastData == 0x9F && mem.sram[0x400] == 0);
    Write(0x8402,0x77);
    CHECK("$8402 write : sound (address & $FFF1)",lastDevice == MEMD_SOUND);
    Write(0x8410,0x5A);
    CHECK("$8410 : SRAM (XOP 5's workspace)",lastDevice == -1 && mem.sram[0x410] == 0x5A && Read(0x8410) == 0x5A);
    mem.sram[0x400] = 0x42;
    CHECK("$8400 read : SRAM",Read(0x8400) == 0x42 && lastDevice == -1);
    CHECK("$8800 read : VDP data",Read(0x8800) == 0xA0 + MEMD_VDP && lastAddress == 0x8800);
    CHECK("$8802 read : VDP status",Read(0x8802) == 0xA0 + MEMD_VDP && lastAddress == 0x8802);
    Write(0x8C02,0x40);
    CHECK("$8C02 write : VDP address",lastDevice == MEMD_VDP && lastAddress == 0x8C02 && lastData == 0x40);
    Write(0x8800,0x11);
    CHECK("$8800 write : not the VDP",lastDevice == -1);
    CHECK("$9000 read : speech",Read(0x9000) == 0xA0 + MEMD_SPEECH);
    Write(0x9400,0x11);CHECK("$9400 write : speech",lastDevice == MEMD_SPEECH);
    CHECK("$9800 read : system GROM",Read(0x9800) == 0xA0 + MEMD_GROM_SYSTEM);
    CHECK("$9802 read : system GROM address",Read(0x9802) && lastAddress == 0x9802);
    Write(0x9C02,0x11);CHECK("$9C02 write : system GROM",lastDevice == MEMD_GROM_SYSTEM);
    CHECK("$F840 : nothing while PTGEN* is 1",(Read(0xF840),lastDevice == -1));

    // ---- The mapper ----
    LoadMap(0,powerUpMap);
    bool same = true;
    for (int i = 0;i < 16;i++) same = same && mem.map[i] == powerUpMap[i];
    CHECK("map file 0 loaded",same);
    Write(0x2000,0xAB);
    CHECK("$2000 : DRAM $000800",mem.dram[0x0800] == 0xAB && Read(0x2000) == 0xAB);
    Write(0xFFFF,0xCD);
    CHECK("$FFFF : DRAM $0087FF",mem.dram[0x87FF] == 0xCD);
    CHECK("DRAM adds the mapper's cycle",(tms9995.waitCycles = 0,Read(0xA000),Write(0xA000,0),tms9995.waitCycles == 2));
    Write(0x0000,0x99);
    CHECK("$0000 write : through the mapper, not ROM0",Read(0x0000) == rom0[0]);
    mem.sram[0x40] = 0xEE;
    Write(0x8810,0x02);                                                             // Save to file 1.
    CHECK("map saved to file 1",mem.sram[0x40] == 0x00 && mem.sram[0x41] == 0xFF && mem.sram[0x4A] == 0x08);
    CHECK("map save holds the CPU 64 cycles",(tms9995.waitCycles = 0,Write(0x8810,0x02),tms9995.waitCycles == 64));
    uint32_t before = mem.map[3];
    Write(0x8810,0x13);
    CHECK("not a command : ignored",mem.map[3] == before);

    // ---- The physical space ----
    uint32_t map[16];memcpy(map,powerUpMap,sizeof(map));
    map[2] = 0xFFA000;map[3] = 0xFFC000;map[10] = 0xF00000;map[11] = 0xF03000;
    map[12] = 0x010000;map[13] = 0x02F000;map[14] = 0x030000;
    LoadMap(1,map);
    CHECK("$FFA000 : ROM1 $0000",Read(0x2000) == rom1[0] && Read(0x2FFF) == rom1[0xFFF]);
    CHECK("$FFC000 : ROM1 $2000",Read(0x3000) == rom1[0x2000]);
    Write(0x2000,rom1[0] ^ 0xFF);
    CHECK("ROM1 : not written",Read(0x2000) == rom1[0]);
    CHECK("$F00000 : Pascal ROM",Read(0xA000) == pascalROM[0] && Read(0xBFFF) == pascalROM[0x3FFF]);
    Write(0xC000,0x21);Write(0xDFFF,0x43);
    CHECK("expansion RAM $010000 and $02FFFF",mem.dram[0x10000] == 0x21 && mem.dram[0x2FFFF] == 0x43);
    CHECK("$030000 : nothing",(Write(0xE000,0x55),Read(0xE000) == 0));
    CHECK("$FF4000 : nothing, no DSR on",Read(0x4000) == 0);
    MEMCRUWrite(0x2700 >> 1,true);
    CHECK("CRU $2700 : ROM1 $4000 at $FF4000",Read(0x4000) == rom1[0x4000] && Read(0x5FFF) == rom1[0x5FFF]);
    MEMCRUWrite(0x2700 >> 1,false);MEMCRUWrite(0x1700 >> 1,true);
    CHECK("CRU $1700 : ROM1 $6000 at $FF4000",Read(0x4000) == rom1[0x6000] && Read(0x5FEF) == rom1[0x7FEF]);
    CHECK("CRU $1700 : OSO at $FF5FF0",Read(0x5FF2) == 0xA0 + MEMD_OSO && lastAddress == 1);
    Write(0x5FFE,0x77);CHECK("OSO write",lastDevice == MEMD_OSO && lastAddress == 7 && lastData == 0x77);
    MEMCRUWrite(0x1700 >> 1,false);
    CHECK("$FF6000 : the cartridge",Read(0x6000) == 0xA0 + MEMD_CARTRIDGE && lastAddress == 0);
    CHECK("$FF7FFF : the cartridge",(Read(0x7FFF),lastAddress == 0x1FFF));
    map[4] = 0x000123;LoadMap(1,map);
    Write(0x4000,0x31);Write(0x4FFF,0x32);
    CHECK("an unaligned base ($000123)",mem.dram[0x123] == 0x31 && mem.dram[0x1122] == 0x32);
    map[4] = 0x00FF80;LoadMap(1,map);                                               // Across DRAM / expansion.
    Write(0x4000,0x61);Write(0x4FFF,0x62);
    CHECK("a page across $010000",mem.dram[0xFF80] == 0x61 && mem.dram[0x10F7F] == 0x62);

    PowerOn(false);LoadMap(0,map);
    Write(0xC000,0x21);
    CHECK("-noexpansion : $010000 is nothing",Read(0xC000) == 0 && mem.dram[0x10000] == 0);

    // ---- Native mode ----
    PowerOn(true);
    for (int i = 0;i < 16;i++) map[i] = (uint32_t)i << 12;                          // 64K DRAM, in order.
    LoadMap(0,map);
    MEMCRUWrite(20,false);
    CHECK("CRU 20 = 0 : native mode",!mem.crus);
    Write(0x0000,0x11);
    CHECK("native : $0000 is mapped (no ROM0)",Read(0x0000) == 0x11 && mem.dram[0] == 0x11);
    Write(0xF000,0x22);
    CHECK("native : SRAM at $F000",mem.sram[0] == 0x22 && Read(0x8000) == mem.dram[0x8000]);
    CHECK("native : map file 0 at $F000",mem.sram[0x04] == 0x00 && mem.sram[0x06] == 0x10);
    Write(0xF800,0x9F);CHECK("native : $F800 sound",lastDevice == MEMD_SOUND);
    CHECK("native : $F810 VDP read",Read(0xF810) == 0xA0 + MEMD_VDP);
    Write(0xF812,0x80);CHECK("native : $F812 VDP write",lastDevice == MEMD_VDP && lastAddress == 0xF812);
    CHECK("native : $F820 speech",Read(0xF820) == 0xA0 + MEMD_SPEECH);
    Write(0xF832,0x00);CHECK("native : $F832 GROM",lastDevice == MEMD_GROM_SYSTEM);
    Write(0xF870,0x02);CHECK("native : $F870 the mapper (save to file 1)",mem.sram[0x46] == 0x10);
    Write(0x8810,0x5A);CHECK("native : $8810 is DRAM",mem.dram[0x8810] == 0x5A);
    Write(0x8400,0x5B);CHECK("native : $8400 is DRAM",mem.dram[0x8400] == 0x5B);
    MEMCRUWrite(21,false);
    CHECK("CRU 21 = 0 : the GROM libraries",Read(0xF840) == 0xA0 + MEMD_GROM_P0 &&
            Read(0xF852) == 0xA0 + MEMD_GROM_P8 && Read(0xF860) == 0xA0 + MEMD_GROM_P3);
    MEMCRUWrite(20,true);
    CHECK("4A mode : the GROM libraries too",Read(0xF840) == 0xA0 + MEMD_GROM_P0);
    Write(0xF000,0x66);
    CHECK("4A mode : $F000 is DRAM",mem.dram[0xF000] == 0x66);

    // ---- Protection ----
    PowerOn(true);
    for (int i = 0;i < 16;i++) map[i] = (uint32_t)i << 12;
    map[10] |= 0x80000000;map[11] |= 0x20000000;map[12] |= 0x40000000;
    LoadMap(0,map);
    mem.dram[0xA000] = 0x10;
    Write(0xA000,0x20);
    CHECK("write protect : not written",mem.dram[0xA000] == 0x10);
    CHECK("write protect : flagged",MEMViolation() && mem.violations == 0x80);
    CHECK("violations read at $8810",Read(0x8810) == 0x80);
    CHECK("and cleared",!MEMViolation() && Read(0x8810) == 0);
    mem.dram[0xB010] = 0x33;
    MEMTrap(0xB000);
    CHECK("read protect : the instruction's own words are fetches",Read(0xB002) == 0 && !MEMViolation());
    CHECK("read protect : a data read is read, and flagged",Read(0xB010) == 0x33 && mem.violations == 0x20);
    Read(0x8810);
    MEMTrap(0xC000);
    CHECK("execute protect : flagged",mem.violations == 0x40);
    Read(0x8810);MEMTrap(0xA000);
    CHECK("no execute protect : not flagged",!MEMViolation());
    CHECK("debugger peek : no side effects",(Write(0xA000,0),MEMPeek(0x8810) == 0x80 && MEMViolation()));

    // ---- CRU $2702 : reset ----
    PowerOn(true);LoadMap(0,powerUpMap);
    MEMCRUWrite(20,false);MEMCRUWrite(21,false);MEMCRUWrite(0x2700 >> 1,true);
    mem.dram[0x0800] = 0x77;
    MEMCRUWrite(0x2702 >> 1,true);
    CHECK("CRU $2702 : a reset asked for",mem.resetRequest && resets == 0);
    resets = 0;
    CHECK("the reset happens before the next instruction",MEMTrap(0x1234) && resets == 1);
    CHECK("reset : 4A mode, GROMs and DSRs off",mem.crus && !mem.ptgen && !mem.internalDSR);
    CHECK("reset : the map and memory kept",mem.map[2] == 0x000800 && mem.dram[0x0800] == 0x77);
    CHECK("then the instruction runs",!MEMTrap(0x1234));

    // ---- The fast path and the slow path agree ----
    srand(1983);
    bool agree = true;
    for (int trial = 0;trial < 200 && agree;trial++) {
        PowerOn(trial & 1);
        static const uint32_t bases[] = { 0,0x000800,0x00F800,0x010000,0x02F800,0x030000,0xF00000,0xF02800,
                                          0xFF0000,0xFF4000,0xFF5000,0xFF6000,0xFF9800,0xFFA000,0xFFB800,0xFFD000 };
        for (int i = 0;i < 16;i++) map[i] = bases[rand() % 16] + (rand() % 4 == 0 ? rand() % 0x1000 : 0);
        LoadMap(0,map);
        MEMCRUWrite(20,rand() & 1);MEMCRUWrite(21,rand() & 1);
        MEMCRUWrite(0x1700 >> 1,rand() & 1);MEMCRUWrite(0x2700 >> 1,rand() & 1);
        for (int i = 0;i < (int)sizeof(mem.dram);i++) mem.dram[i] = (uint8_t)(i * 7 + (i >> 8));
        for (uint32_t a = 0;a < 0x10000 && agree;a++) {
            tms9995.waitCycles = 0;
            uint8_t fast = MEMReadFast(a);uint32_t fastWaits = tms9995.waitCycles;
            tms9995.waitCycles = 0;
            uint8_t slow = MEMRead(a);uint32_t slowWaits = tms9995.waitCycles;
            if (fast != slow || fastWaits != slowWaits) {
                agree = false;
                printf("  at %04X : fast %02X (%u waits), slow %02X (%u waits)\n",a,fast,fastWaits,slow,slowWaits);
            }
        }
    }
    CHECK("the page table reads as the decoders do (200 random maps)",agree);

    printf("%d checks, %d failed\n",checks,failures);
    return failures ? 1 : 0;
}
