// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sn76496.c
//      Purpose :   The SN76496 (TMS9919) sound chip.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A byte with bit 7 set latches a register (bits 6-4 : channel, and tone or volume)
//      and writes its low 4 bits ; a byte with bit 7 clear writes the high 6 bits of the
//      latched tone (or the low 4 of a volume or the noise control). The counters run at
//      the clock / 16 ; a tone's output flips each time its 10 bit counter reaches 0 (a
//      divider of 0 counts as $400). The noise is a 15 bit shift register (white : taps
//      0 and 1 ; periodic : bit 0 only), clocked at the clock / 512, / 1024, / 2048 or by the rising edges of
//      tone 3's flips, and reset when the noise control is written.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "sn76496_module.h"

#define CHIP_RATE       (SN76_CLOCK / 16)                                           // The counters' clock.

static uint16_t tone[3];                                                            // Dividers, 10 bits.
static uint8_t volume[4];                                                           // Attenuation, 0 (loudest) - 15 (off).
static uint8_t noiseControl;                                                        // FB, NF1 NF0
static int latched;                                                                 // The latched register (0-7).

static int32_t counter[4];                                                          // Counters, in chip ticks * 65536.
static bool output[4];                                                              // The square waves, and the noise's bit.
static uint16_t shifter = 0x4000;                                                   // The noise shift register.
static int32_t step = 65536;                                                        // Chip ticks a sample, * 65536.

//
//      Levels for 0-15 : 2dB a step, 15 off. A quarter of the range each, so the three
//      tones and the noise at full volume do not clip.
//
static const int16_t levels[16] = {
    8191,6506,5168,4105,3261,2590,2057,1634,1298,1031,819,650,516,410,326,0
};

/**
 * @brief      Power on : silent, the registers clear.
 */
void SN76Reset(void) {
    memset(tone,0,sizeof(tone));
    for (int i = 0;i < 4;i++) { volume[i] = 15;counter[i] = 0;output[i] = false; }
    noiseControl = 0;latched = 0;shifter = 0x4000;
}

/**
 * @brief      The output's sample rate.
 */
void SN76SetSampleRate(int rate) {
    if (rate > 0) step = (int32_t)(((int64_t)CHIP_RATE << 16) / rate);
}

/**
 * @brief      A byte written to the chip.
 */
void SN76Write(uint8_t data) {
    if (data & 0x80) {                                                              // Latch and write the low bits.
        latched = (data >> 4) & 7;
        int ch = latched >> 1;
        if (latched & 1) volume[ch] = data & 15;
        else if (ch < 3) tone[ch] = (tone[ch] & 0x3F0) | (data & 15);
        else { noiseControl = data & 7;shifter = 0x4000; }
    } else {                                                                        // Data : the latched register.
        int ch = latched >> 1;
        if (latched & 1) volume[ch] = data & 15;
        else if (ch < 3) tone[ch] = (tone[ch] & 0x00F) | ((data & 0x3F) << 4);
        else { noiseControl = data & 7;shifter = 0x4000; }
    }
}

/**
 * @brief      Step the noise's shift register once.
 */
static void _Noise(void) {
    uint16_t in = (noiseControl & 4) ? ((shifter ^ (shifter >> 1)) & 1) : (shifter & 1);
    shifter = (uint16_t)((shifter >> 1) | (in << 14));
    output[3] = shifter & 1;
}

/**
 * @return     The next sample.
 */
int16_t SN76GetSample(void) {
    int32_t mix = 0;
    for (int ch = 0;ch < 3;ch++) {
        int32_t period = (tone[ch] == 0 ? 0x400 : tone[ch]) << 16;
        counter[ch] -= step;
        int flips = 0;
        while (counter[ch] <= 0) { counter[ch] += period;output[ch] = !output[ch];flips++; }
        if (ch == 2 && (noiseControl & 3) == 3) while (flips-- > 0) if (output[2]) _Noise();
        if (tone[ch] != 1) {                                                         // Dividers of 1 are above hearing :
            mix += output[ch] ? levels[volume[ch]] : -levels[volume[ch]];           // a steady level (sample playback).
        } else {
            mix += levels[volume[ch]];
        }
    }
    if ((noiseControl & 3) != 3) {                                                  // The noise at its own rate.
        int32_t period = (32 << (noiseControl & 3)) << 16;                       // Shifts at the clock / 512, 1024, 2048.
        counter[3] -= step;
        while (counter[3] <= 0) { counter[3] += period;_Noise(); }
    }
    mix += output[3] ? levels[volume[3]] : -levels[volume[3]];
    return (int16_t)mix;
}

uint16_t SN76GetTone(int channel) {
    return tone[channel % 3];
}

uint8_t SN76GetVolume(int channel) {
    return volume[channel & 3];
}
