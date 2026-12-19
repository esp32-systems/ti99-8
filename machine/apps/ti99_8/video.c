// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      video.c
//      Purpose :   The VDP (the library's V9938, used in its TMS9918 modes) and the sound
//                  chip, on the machine : their ports, the picture, the sound, the frame.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The VDP's ports : address bit 1 chooses data (0) or the status / register port
//      (1), its ports 0 and 1. Its interrupt goes to 9901 INT2. A frame is 262 lines
//      (TMS9118, 60Hz) or 313 (TMS9129, 50Hz) ; the VDP's 240 lines of picture and
//      border are the first 240, each shown twice in the 480 line output, its 320 dots
//      each twice in 640.
//
//      The colours are the TMS9918's (the TMS9118 has no palette).
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "machine.h"
#include "vdp_module_local.h"

static int frameLines = 262;                                                        // Lines a frame.

//
//      The TMS9918 colours as $0RGB (0, transparent, as black). 16 : black.
//
static const uint16_t palette[OUT_COLOURS] = {
    0x000,0x000,0x2C4,0x5D7,0x55E,0x77F,0xD54,0x4EF,
    0xF55,0xF77,0xDC5,0xEC8,0x2B3,0xC5B,0xCCC,0xFFF,
    0x000
};

/**
 * @brief      The VDP's interrupt to the 9901.
 */
static inline void _VDPInterrupt(void) {
    T9901SetInput(2,VDPInterrupt());
}

static uint8_t _VDPRead(uint16_t address) {
    VAQVDPWait();
    uint8_t b = VDPReadPort((address >> 1) & 1);
    if (address & 2) _VDPInterrupt();                                               // Reading the status clears it.
    return b;
}

static void _VDPWrite(uint16_t address,uint8_t data) {
    VAQVDPWait();
    VDPWritePort((address >> 1) & 1,data);
    if (address & 2) _VDPInterrupt();                                               // The enable may have changed.
}

static void _SoundWrite(uint16_t address,uint8_t data) {
    (void)address;
    SN76Write(data);
}

/**
 * @brief      Output line y (0-479).
 */
static void _RenderLine(int y,uint8_t *pixels) {
    uint8_t line[VDP_LINE_MAX];
    int n = VDPRenderLine(y / 2,line);
    if (n == 640) { memcpy(pixels,line,640);return; }
    if (n != 320) { memset(pixels,OUT_VIDEO_BLACK,OUT_VIDEO_WIDTH);return; }        // (Never : 320 or 640.)
    for (int x = 0;x < 320;x++) pixels[2*x] = pixels[2*x+1] = line[x] & 15;
}

static uint16_t _GetPalette(int index) {
    return (index >= 0 && index < OUT_COLOURS) ? palette[index] : 0;
}

static uint32_t _PaletteVersion(void) {
    return 1;
}

static const OUTVIDEOSOURCE videoSource = { _RenderLine,_GetPalette,_PaletteVersion };

static void _SoundReset(void) { SN76Reset(); }
static void _SoundSetRate(int rate) { SN76SetSampleRate(rate);TMS52SetSampleRate(rate); }
static bool muted = false;

static void _SoundGetSample(int16_t *left,int16_t *right) {
    int32_t s = SN76GetSample() + TMS52GetSample();                                 // The sound chip and the speech.
    if (s > 32767) s = 32767;                                                       // Run while muted : the chips
    if (s < -32768) s = -32768;                                                     // keep their place.
    *left = *right = muted ? 0 : (int16_t)s;
}

/**
 * @brief      Sound off (the menu, -mute) or on.
 */
void VIDSetMute(bool mute) {
    muted = mute;
}

static const OUTSOUNDSOURCE soundSource = { _SoundReset,_SoundSetRate,_SoundGetSample };

/**
 * @brief      Start : the outputs, the ports. fiftyHz : the TMS9129.
 */
void VIDInitialise(bool fiftyHz) {
    frameLines = fiftyHz ? 313 : 262;
    VDPReset();
    SN76Reset();
    OUTSetVideoSource(&videoSource);
    OUTSetSoundSource(&soundSource);
    MEMSetDevice(MEMD_VDP,_VDPRead,_VDPWrite);
    MEMSetDevice(MEMD_SOUND,NULL,_SoundWrite);
}

/**
 * @brief      Reset (the console's reset : the VDP and the sound chip).
 */
void VIDReset(void) {
    VDPReset();
    SN76Reset();
    _VDPInterrupt();
}

/**
 * @return     Lines in a frame.
 */
int VIDFrameLines(void) {
    return frameLines;
}

/**
 * @brief      Line n of the frame has been scanned : the VDP's flags and interrupt.
 */
void VIDEndLine(int line) {
    if (line == 0) VDPStartFrame();
    if (line < VDP_DISPLAY_LINES) VDPBeamLine(line);
    _VDPInterrupt();
}

/**
 * @return     VDP register n (the checks).
 */
uint8_t VIDGetRegister(int n) {
    return vdp.reg[n & 63];
}

/**
 * @brief      Row n (0-23) of the screen as text, from the name table (the checks) : the
 *             characters 32-127, and BASIC's (the character + $60) ; others are '.'.
 *
 * @return     The columns : 40 in text mode, else 32.
 */
int VIDScreenText(int row,char *text) {
    int columns = (vdp.reg[1] & 0x10) ? 40 : 32;
    uint32_t base = (uint32_t)(vdp.reg[2] & 0x0F) << 10;
    for (int x = 0;x < columns;x++) {
        uint8_t c = vdpVRAM[(base + row * columns + x) & 0x3FFF];
        if (c >= 0x80 && c < 0xE0) c -= 0x60;
        text[x] = (c >= 32 && c < 127) ? (char)c : '.';
    }
    text[columns] = '\0';
    return columns;
}

/**
 * @return     The machine's picture (the menu draws over it).
 */
const OUTVIDEOSOURCE *VIDVideoSource(void) {
    return &videoSource;
}
