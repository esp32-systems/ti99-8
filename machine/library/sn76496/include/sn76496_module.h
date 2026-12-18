// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sn76496_module.h
//      Purpose :   The SN76496 (TMS9919) sound chip : three square wave tones and a noise
//                  channel, each with a 2dB step attenuator.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The chip is written a byte at a time (SN76Write). Samples are made for the output
//      at its own rate (SN76GetSample, from the sound task or thread) : the registers are
//      read as they are when each sample is made.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

#define SN76_CLOCK      (3579545)                                                   // The 99/8's clock to the chip (Hz).

void SN76Reset(void);                                                               // Power on : all channels silent.
void SN76SetSampleRate(int rate);                                                   // The output's samples a second.
APIX void SN76Write(uint8_t data);                                                  // A byte written to the chip.
int16_t SN76GetSample(void);                                                        // The next sample (mono).
uint16_t SN76GetTone(int channel);                                                  // Channel 0-2's divider (the checks).
uint8_t SN76GetVolume(int channel);                                                 // Channel 0-3's attenuation, 0-15.
