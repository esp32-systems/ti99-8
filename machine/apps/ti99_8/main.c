// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The TI-99/8 application. Stage 1 (the framework) : a check that the
//                  display and the sound work, on the board and the PC : the 16 TMS9918
//                  colours as bars, and a 1kHz beep for half a second at the start.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdint.h>
#include <stdbool.h>

#include "ti99_8.h"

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
    LOG("TI-99/8 : stage 1, the framework check (colour bars, a beep).");
    while (COMAppRunning()) COMUpdate();                                            // Display, USB, keys.
    return 0;
}
