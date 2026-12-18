// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound_module.h
//      Purpose :   Sound : plays the machine's sound (output_module.h) through the ES8311 codec to the 3.5mm
//                  jack, mono (or SDL in the runtime, in stereo).
//      Date :      7th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#include "common_module.h"
#include "output_module.h"

void SNDInitialise(void);                                                           // Start the sound output, the source reset.
void SNDMute(bool mute);                                                            // Silence, the source not run (debugger)
APIX int SNDGetSampleFrequency(void);                                               // Samples a second of the output
APIX void SNDSetVolume(int volume);                                                 // Output volume, 0-100.
APIX void SNDBeep(int frequency,int ms);                                            // A square wave beep, over the machine's sound.
APIX void SNDPlaySample(const int16_t *data,uint32_t count,uint32_t rate);         // 16 bit mono samples, over the machine's sound.
APIX bool SNDIsSamplePlaying(void);
