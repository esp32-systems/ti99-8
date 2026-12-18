// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The TI-99/8 application. Stages 1-2 (the framework and the CPU) : the 16
//                  TMS9918 colours as bars and a 1kHz beep (the display and the sound), and
//                  the TMS9995 running a benchmark loop at the TI-99/8's speed, with the
//                  debugger (F6), logging the speed it reaches and how much it could.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "ti99_8.h"

#define CPU_CLOCK_HZ    (10738635 / 4)                                              // CLKOUT : the crystal / 4.
#define CPU_CLOCK_KHZ   ((CPU_CLOCK_HZ + 500) / 1000)
#define CPU_SLICE       (1000)                                                      // Cycles run at a time.

static uint8_t memory[0x10000];                                                     // 64K of RAM, for now.

#define CPU_READ(a)             (memory[(uint16_t)(a)])
#define CPU_WRITE(a,d)          (memory[(uint16_t)(a)] = (d))
#define CPU_READ_WORD(a)        ((uint16_t)((memory[(uint16_t)(a)] << 8) | memory[(uint16_t)((a)+1)]))
#define CPU_CRU_IN(bit)         (1)
#define CPU_CRU_OUT(bit,value)  {}

#include "cpu_execute.h"

//
//      The benchmark, at $0100 (asl) : a loop of the usual instructions.
//
//      start:  li r1,>2000 / li r2,>3000 / li r3,256
//      lp:     mov *r1+,*r2+ / movb @>1000(r3),r4 / a r4,r5 / sla r5,1 / ci r3,0 / dec r3 / jne lp
//              bl @sub / jmp start
//      sub:    inct r6 / b *r11
//
static const uint8_t bench[] = {
    0x02,0x01,0x20,0x00,0x02,0x02,0x30,0x00,0x02,0x03,0x01,0x00,
    0xCC,0xB1,0xD1,0x23,0x10,0x00,0xA1,0x44,0x0A,0x15,0x02,0x83,
    0x00,0x00,0x06,0x03,0x16,0xF7,0x06,0xA0,0x01,0x24,0x10,0xEE,
    0x05,0xC6,0x04,0x5B
};

static void ResetMachine(void) {
    memset(memory,0,sizeof(memory));
    memory[0] = 0x83;memory[1] = 0x00;memory[2] = 0x01;memory[3] = 0x00;           // WP $8300, PC $0100
    memcpy(memory + 0x0100,bench,sizeof(bench));
    CPUReset();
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
    LOG("TI-99/8 : stages 1-2, colour bars, a beep, the TMS9995 benchmark.");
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
    return 0;
}
