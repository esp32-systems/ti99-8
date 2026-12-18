// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      output_module.h
//      Purpose :   The machine independent link between the display and sound outputs and
//                  the emulated chips that make the picture and the sound.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The display (HDMI on the board, a window in the runtime) shows a 640 x 480 picture, a
//      line at a time, as indices into a palette of OUT_COLOURS colours. The machine gives it
//      a video source : a function that draws one line, and the palette. The sound output
//      (the codec on the board, SDL in the runtime) asks a sound source for each stereo
//      sample. Until a machine sets them, the picture is black and the sound silent.
//
//      Drawing a line and making a sample are called from other tasks (the display task on
//      core 1 and the sound task on the board ; SDL's audio thread in the runtime) : the
//      sources must not take long, and must not mind being called while the CPU runs.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

#define OUT_VIDEO_WIDTH     (640)                                                   // The picture's size, in pixels.
#define OUT_VIDEO_HEIGHT    (480)
#define OUT_COLOURS         (17)                                                    // Palette entries : 0-15, and
#define OUT_VIDEO_BLACK     (16)                                                    // black, for outside the picture.

typedef struct _OutVideoSource {
    void (*renderLine)(int y,uint8_t *pixels);                                      // Line y (0-479) : OUT_VIDEO_WIDTH indices.
    uint16_t (*getPalette)(int index);                                              // Entry 0-16 as $0RGB.
    uint32_t (*paletteVersion)(void);                                               // Changes whenever the palette does.
} OUTVIDEOSOURCE;

typedef struct _OutSoundSource {
    void (*reset)(void);                                                            // Silent, as at power on.
    void (*setSampleRate)(int rate);                                                // The output's samples a second.
    void (*getSample)(int16_t *left,int16_t *right);                                // The next stereo sample.
} OUTSOUNDSOURCE;

APIX void OUTSetVideoSource(const OUTVIDEOSOURCE *source);                           // NULL : black.
APIX void OUTSetSoundSource(const OUTSOUNDSOURCE *source);                           // NULL : silence.
//
//      Used by the display and the sound output.
//
APIX void OUTRenderLine(int y,uint8_t *pixels);
APIX uint16_t OUTGetPalette(int index);
APIX uint32_t OUTPaletteVersion(void);
APIX void OUTSoundReset(void);
APIX void OUTSoundSetSampleRate(int rate);
APIX void OUTSoundGetSample(int16_t *left,int16_t *right);
