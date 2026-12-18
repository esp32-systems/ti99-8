// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The TI-99/8 application. Stage 4 : the TMS9995 runs ROM0 through the
//                  memory (memory.c), at the TI-99/8's speed, with the debugger (F6),
//                  logging the speed it reaches and how much it could. The picture and
//                  sound are still stage 1's : the 16 TMS9918 colours as bars, a 1kHz beep.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include <stdio.h>
#include <stdlib.h>

#include "machine.h"

#define CPU_SLICE       (1000)                                                      // Cycles run at a time.

#define CPU_READ(a)             MEMReadFast((uint16_t)(a))
#define CPU_WRITE(a,d)          MEMWriteFast((uint16_t)(a),(uint8_t)(d))
#define CPU_PEEK(a)             MEMPeek((uint16_t)(a))
#define CPU_CRU_IN(bit)         (1)
#define CPU_CRU_OUT(bit,value)  MEMCRUWrite((bit),(value) != 0)
#define CPU_TRAP(pc)            ((mem.protectPages != 0 || mem.resetRequest) ? MEMTrap(pc) : false)

#include "cpu_execute.h"

/**
 * @brief      Power on : the memory cleared, the CPU from ROM0's reset vector.
 */
static void ResetMachine(void) {
    MEMReset(true);
    CPUReset();
}

/**
 * @brief      -state <file> : the machine's state at the end, for the checks (scripts/test.py).
 */
static void WriteState(const char *fileName) {
    FILE *f = fopen(fileName,"w");
    if (f == NULL) return;
    fprintf(f,"PC %04X\nWP %04X\nST %04X\nCRUS %d\nPTGEN %d\nCYCLES %llu\n",tms9995.pc,tms9995.wp,tms9995.st,
            mem.crus,mem.ptgen,(unsigned long long)tms9995.totalCycles);
    for (int i = 0;i < 16;i++) fprintf(f,"MAP%X %08X\n",i,(unsigned)mem.map[i]);
    for (int i = 0;i < SRAM_SIZE;i += 2) fprintf(f,"SRAM%03X %02X%02X\n",i,mem.sram[i],mem.sram[i+1]);
    fclose(f);
}

//
//      The TMS9918 colours as $0RGB (0, transparent, shown as black). 16 is black, outside
//      the picture.
//
static const uint16_t palette[OUT_COLOURS] = {
    0x000,0x000,0x2C4,0x5D7,0x55E,0x77F,0xD54,0x4EF,
    0xF55,0xF77,0xDC5,0xEC8,0x2B3,0xC5B,0xCCC,0xFFF,
    0x000
};

/**
 * @brief      Line y : 16 bars of 40 pixels, colours 0-15 ; the bottom quarter in reverse.
 */
static void RenderLine(int y,uint8_t *pixels) {
    for (int x = 0;x < OUT_VIDEO_WIDTH;x++) {
        int bar = x / (OUT_VIDEO_WIDTH / 16);
        pixels[x] = (uint8_t)(y >= OUT_VIDEO_HEIGHT * 3 / 4 ? 15 - bar : bar);
    }
}

static uint16_t GetPalette(int index) {
    return (index >= 0 && index < OUT_COLOURS) ? palette[index] : 0;
}

static uint32_t PaletteVersion(void) {
    return 1;
}

static const OUTVIDEOSOURCE videoSource = { RenderLine,GetPalette,PaletteVersion };

//
//      The sound : a 1kHz square wave for the first half second.
//
static int sampleRate = 44100;
static uint32_t sampleCount = 0;

static void SoundReset(void) {
    sampleCount = 0;
}

static void SoundSetRate(int rate) {
    sampleRate = rate;
}

static void SoundGetSample(int16_t *left,int16_t *right) {
    int16_t s = 0;
    if (sampleRate > 0 && sampleCount < (uint32_t)sampleRate / 2) {
        s = ((sampleCount * 2000 / sampleRate) & 1) ? 6000 : -6000;
        sampleCount++;
    }
    *left = *right = s;
}

static const OUTSOUNDSOURCE soundSource = { SoundReset,SoundSetRate,SoundGetSample };

int MAINPROGRAM(int argc,char *argv[]) {
    OUTSetVideoSource(&videoSource);
    OUTSetSoundSource(&soundSource);
    SNDInitialise();                                                                // The sound output
    KBDInitialise();                                                                // The keyboard
    HIDInitialise();                                                                // The mouse and gamepads
    DSPInitialise();                                                                // Start drawing the video.
    LOG("TI-99/8 : stage 4, the memory : ROM0 boots as far as it can without the GROMs.");
    const char *stateFile = NULL;
    bool expansion = true;
    for (int i = 1;i < argc;i++) {
        if (strcmp(argv[i],"-noexpansion") == 0) expansion = false;                  // -noexpansion : 64K DRAM only
        if (strcmp(argv[i],"-state") == 0 && i+1 < argc) stateFile = argv[i+1];      // -state <file> : at the end
    }
    MEMSetExpansion(expansion);
    ResetMachine();
    #ifdef CPU_DEBUGGER
    DBGSetResetHandler(ResetMachine);                                               // F1 resets everything.
    #endif
    uint32_t lastClock = COMClock();
    int32_t budget = 0;
    uint32_t reportTime = COMClock();                                               // Every 5s, the speed (the log).
    uint64_t reportCycles = tms9995.totalCycles,busyMicroseconds = 0;
    while (COMAppRunning()) {
        uint32_t now = COMClock();                                                  // Cycles for the time passed.
        budget += (now - lastClock) * CPU_CLOCK_KHZ;
        lastClock = now;
        if (budget > 20 * CPU_CLOCK_KHZ) budget = 20 * CPU_CLOCK_KHZ;               // No catching up after a stall.
        uint64_t start = COMClockMicroseconds();
        while (budget > 0 && COMAppRunning()) budget -= CPUExecute(CPU_SLICE);
        busyMicroseconds += COMClockMicroseconds() - start;
        COMUpdate();                                                                // Display, USB, keys.
        if (COMClock() - reportTime >= 5000) {
            uint32_t ms = COMClock() - reportTime;
            uint64_t cycles = tms9995.totalCycles - reportCycles;
            LOG("TMS9995 at %u kHz (needs %u) : %u%% busy, could reach %u kHz",
                    (unsigned)(cycles / ms),(unsigned)CPU_CLOCK_KHZ,(unsigned)(busyMicroseconds / 10 / ms),
                    (unsigned)(busyMicroseconds ? cycles * 1000 / busyMicroseconds : 0));
            reportTime += ms;reportCycles = tms9995.totalCycles;busyMicroseconds = 0;
        }
    }
    if (stateFile != NULL) WriteState(stateFile);
    return 0;
}
