// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      render.c
//      Purpose :   Graphic display renderer : shows the machine's picture (output_module.h).
//      Date :      17th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>
#include "output_module.h"

/**
 * @brief      Start the display. On the board this starts the HDMI output and the display
 *             task ; here the video is drawn by RNDRender() each frame.
 */
void DSPInitialise(void) {
}

/**
 * @return     Lines not ready in time : there are none here.
 */
uint32_t DSPGetLateLines(void) {
    return 0;
}

/**
 * @brief      The board's debugger hook : the runtime's debugger draws the window itself.
 */
void DSPSetLineOverride(DSPLINEOVERRIDE override) {
}

/**
 * @brief      Render the display, a line at a time, as the board does : each video pixel
 *             AS_SCALEX x AS_SCALEY on the window, inside an 8 pixel border.
 *
 * @param      surface  The surface to render it on ; NULL (headless) draws nothing.
 */
void RNDRender(SDL_Surface *surface) {
    static uint8_t pixels[OUT_VIDEO_WIDTH] __attribute__((aligned(4)));
    if (surface == NULL) return;
    Uint32 colours[OUT_VIDEO_BLACK+1];
    for (int i = 0;i <= OUT_VIDEO_BLACK;i++) {
        uint16_t c = OUTGetPalette(i);
        colours[i] = SDL_MapSurfaceRGB(surface,((c >> 8) & 15) * 17,((c >> 4) & 15) * 17,(c & 15) * 17);
    }
    SDL_Rect rc;
    for (int y = 0;y < OUT_VIDEO_HEIGHT;y++) {
        OUTRenderLine(y,pixels);
        rc.y = y * AS_SCALEY + 8;rc.h = AS_SCALEY;
        for (int x = 0;x < OUT_VIDEO_WIDTH;) {                                      // Draw runs of the same colour.
            int run = 1;
            while (x + run < OUT_VIDEO_WIDTH && pixels[x + run] == pixels[x]) run++;
            rc.x = x * AS_SCALEX + 8;rc.w = run * AS_SCALEX;
            SDL_FillSurfaceRect(surface,&rc,colours[pixels[x]]);
            x += run;
        }
    }
}

/**
 * @brief      Save the screen, 640 x 480, as a BMP file (-screenshot).
 *
 * @param[in]  fileName  The file
 */
void RNDSaveScreen(const char *fileName) {
    static uint8_t pixels[OUT_VIDEO_WIDTH] __attribute__((aligned(4)));
    SDL_Surface *surface = SDL_CreateSurface(OUT_VIDEO_WIDTH,OUT_VIDEO_HEIGHT,SDL_PIXELFORMAT_XRGB8888);
    if (surface == NULL) { printf("Can't make the screenshot : %s\n",SDL_GetError());return; }
    for (int y = 0;y < OUT_VIDEO_HEIGHT;y++) {
        OUTRenderLine(y,pixels);
        uint32_t *row = (uint32_t *)((uint8_t *)surface->pixels + y * surface->pitch);
        for (int x = 0;x < OUT_VIDEO_WIDTH;x++) {
            uint16_t c = OUTGetPalette(pixels[x]);
            row[x] = (((c >> 8) & 15) * 17 << 16) | (((c >> 4) & 15) * 17 << 8) | ((c & 15) * 17);
        }
    }
    if (!SDL_SaveBMP(surface,fileName)) printf("Can't save %s : %s\n",fileName,SDL_GetError());
    SDL_DestroySurface(surface);
}
