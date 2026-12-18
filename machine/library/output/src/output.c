// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      output.c
//      Purpose :   The video and sound sources the display and sound outputs use.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "output_module.h"

static const OUTVIDEOSOURCE *volatile video = NULL;                                 // The machine's, NULL until set.
static const OUTSOUNDSOURCE *volatile sound = NULL;
static volatile uint32_t sourceVersion = 0;                                         // Changes when the video source does.
static int sampleRate = 0;                                                          // The sound output's, 0 until it says.

/**
 * @brief      Set the video source : what the display shows.
 *
 * @param[in]  source  The source (kept, not copied), NULL for a black picture.
 */
void OUTSetVideoSource(const OUTVIDEOSOURCE *source) {
    video = source;
    sourceVersion++;                                                                // The palette may be another.
}

/**
 * @brief      Set the sound source : what the sound output plays. It is reset, and told the
 *             sample rate if the output has given it.
 *
 * @param[in]  source  The source (kept, not copied), NULL for silence.
 */
void OUTSetSoundSource(const OUTSOUNDSOURCE *source) {
    sound = NULL;                                                                   // Not used while it is set up.
    if (source != NULL) {
        source->reset();
        if (sampleRate != 0) source->setSampleRate(sampleRate);
    }
    sound = source;
}

/**
 * @brief      Draw one line of the picture.
 *
 * @param[in]  y       The line, 0 to OUT_VIDEO_HEIGHT-1
 * @param      pixels  OUT_VIDEO_WIDTH palette indices
 */
void KEEPINRAM(OUTRenderLine)(int y,uint8_t *pixels) {
    const OUTVIDEOSOURCE *v = video;
    if (v == NULL) memset(pixels,OUT_VIDEO_BLACK,OUT_VIDEO_WIDTH);
    else v->renderLine(y,pixels);
}

/**
 * @return     Palette entry index (0-16) as $0RGB.
 */
uint16_t OUTGetPalette(int index) {
    const OUTVIDEOSOURCE *v = video;
    return (v == NULL || index == OUT_VIDEO_BLACK) ? 0x000 : v->getPalette(index);
}

/**
 * @return     A number that changes whenever the palette (or the source) does.
 */
uint32_t OUTPaletteVersion(void) {
    const OUTVIDEOSOURCE *v = video;
    return sourceVersion * 0x10000 + ((v == NULL) ? 0 : v->paletteVersion());
}

/**
 * @brief      Reset the sound source : silent.
 */
void OUTSoundReset(void) {
    const OUTSOUNDSOURCE *s = sound;
    if (s != NULL) s->reset();
}

/**
 * @brief      The sound output's sample rate, given to the source now and to any set later.
 *
 * @param[in]  rate  Samples a second
 */
void OUTSoundSetSampleRate(int rate) {
    sampleRate = rate;
    const OUTSOUNDSOURCE *s = sound;
    if (s != NULL) s->setSampleRate(rate);
}

/**
 * @brief      The next stereo sample : 0 (silence) if there is no source.
 */
void KEEPINRAM(OUTSoundGetSample)(int16_t *left,int16_t *right) {
    const OUTSOUNDSOURCE *s = sound;
    if (s == NULL) { *left = *right = 0;return; }
    s->getSample(left,right);
}
