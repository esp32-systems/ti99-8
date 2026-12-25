// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_display.c
//      Purpose :   The TI-99/8's picture, on the display.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The VDP draws 240 lines of 320 pixels : the picture, 256 x 192, in its border. A pixel is 3 x 3 : 960 x 720,
//      which is 4 : 3, in the middle of the display.
//
//      Each line is kept as it is made, and only those that have changed are sent to the display (on the board, by DMA
//      from internal RAM).
//
//      The colours are the TMS9918's, as the TMS9118 has no palette.
//

#include <string.h>
#include "ti8_local.h"
#include "display_module.h"
#include "vdp_module.h"

#define PIXEL           (3)
#define LINE_PIXELS     (320)
#define PICTURE_WIDTH   (LINE_PIXELS * PIXEL)
#define PICTURE_X       ((DSP_WIDTH - PICTURE_WIDTH) / 2)

static const uint32_t colours[16] = {                                               // 0 is transparent, so black
    0x000000,0x000000,0x22CC44,0x55DD77,0x5555EE,0x7777FF,0xDD5544,0x44EEFF,
    0xFF5555,0xFF7777,0xDDCC55,0xEECC88,0x22BB33,0xCC55BB,0xCCCCCC,0xFFFFFF
};

static uint8_t picture[VDP_DISPLAY_LINES][LINE_PIXELS];
static bool changed[VDP_DISPLAY_LINES];                                             // Since it was sent
static bool drawAll = true;

void TI8ClearDisplay(void) {
    DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0x000000);
    DSPFlush(0,DSP_HEIGHT);
    drawAll = true;
}

/**
 * @brief      The VDP's line, as the beam gets to it. Not drawn, its sprites are still looked at, as they set flags.
 */
void VIDDrawLine(int line,bool draw) {
    static uint8_t pixels[VDP_LINE_MAX];
    if (!draw) { VDPSkipLine(line);return; }
    VDPRenderLine(line,pixels);
    if (memcmp(picture[line],pixels,LINE_PIXELS) == 0) return;
    memcpy(picture[line],pixels,LINE_PIXELS);
    changed[line] = true;
}

void TI8DrawPicture(void) {
    for (int y = 0;y < VDP_DISPLAY_LINES;y++) {
        if (!drawAll && !changed[y]) continue;
        changed[y] = false;
        uint8_t *buffer = DSPRowBuffer(),*p = buffer + PICTURE_X * DSP_BYTES_PER_PIXEL;
        for (int x = 0;x < LINE_PIXELS;x++) {
            const uint32_t rgb = colours[picture[y][x] & 15];
            const uint8_t b = rgb,g = rgb >> 8,r = rgb >> 16;
            for (int i = 0;i < PIXEL;i++) { *p++ = b;*p++ = g;*p++ = r; }
        }
        DSPRowOutput(buffer,PICTURE_X * DSP_BYTES_PER_PIXEL,PICTURE_WIDTH * DSP_BYTES_PER_PIXEL,y * PIXEL,PIXEL);
    }
    drawAll = false;
}

/**
 * @brief      Save the picture's pixels, a byte each, for TI8SaveState().
 */
void TI8WritePicture(FILE *f) { fwrite(picture,sizeof(picture),1,f); }
