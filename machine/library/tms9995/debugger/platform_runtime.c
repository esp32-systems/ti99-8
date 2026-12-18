// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      platform_runtime.c
//      Purpose :   TMS9995 debugger : the SDL3 runtime's screen and sound.
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#ifdef RUNTIME

#include <SDL3/SDL.h>
#include <runtime.h>
#include "common_module.h"
#include "tms9995_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

static SDL_Surface *surface;

/**
 * @brief      Fill a rectangle with a 12 bit colour
 */
static void Fill(int x,int y,int w,int h,int colour) {
    SDL_Rect rc = { x,y,w,h };
    SDL_FillSurfaceRect(surface,&rc,SDL_MapSurfaceRGB(surface,((colour >> 8) & 15) * 17,((colour >> 4) & 15) * 17,(colour & 15) * 17));
}

/**
 * @brief      Draw the debugger's screen (the grid), scaled to fit the window, if it is
 *             showing. Called each frame.
 *
 * @param      target  Window surface
 *
 * @return     true if it drew it.
 */
bool DBGRender(struct SDL_Surface *target) {
    if (!dbg.showing) return false;
    surface = target;
    int scale = surface->w / (GRID_WIDTH * CELL_WIDTH);                             // Biggest that fits.
    if (surface->h / (GRID_HEIGHT * CELL_HEIGHT) < scale) scale = surface->h / (GRID_HEIGHT * CELL_HEIGHT);
    if (scale < 1) scale = 1;
    int xOrigin = (surface->w - GRID_WIDTH * CELL_WIDTH * scale) / 2;
    int yOrigin = (surface->h - GRID_HEIGHT * CELL_HEIGHT * scale) / 2;
    Fill(0,0,surface->w,surface->h,dbgColours[DBG_BACKGROUND]);
    for (int row = 0;row < GRID_HEIGHT;row++) {
        for (int col = 0;col < GRID_WIDTH;col++) {
            DBGCELL *cell = &dbgGrid[row][col];
            int x = xOrigin + (col * CELL_WIDTH + dbgRowShift[row]) * scale,y = yOrigin + row * CELL_HEIGHT * scale;
            int colour = dbgColours[cell->colours >> 4];
            if ((cell->colours & 15) != DBG_BACKGROUND)
                Fill(x,y,CELL_WIDTH * scale,CELL_HEIGHT * scale,dbgColours[cell->colours & 15]);
            const uint8_t *glyph = debuggerFont + (cell->character - 0x20) * 5;
            for (int column = 0;column < 5;column++) {                              // Each column, runs of set pixels.
                uint8_t bits = glyph[column];
                for (int line = 0;line < 7;) {
                    if ((bits & (1 << line)) == 0) { line++;continue; }
                    int start = line;
                    while (line < 7 && (bits & (1 << line)) != 0) line++;
                    Fill(x + column * scale,y + start * scale,scale,(line - start) * scale,colour);
                }
            }
        }
    }
    return true;
}

/**
 * @brief      The board's display hook : not used here.
 */
bool DBGRenderLine(int line,uint16_t *rgb) {
    return false;
}

/**
 * @brief      Nothing to set up : the window is drawn by DBGRender().
 */
void DBGPlatformStart(void) {
}

/**
 * @brief      Sound on (running) or off (stopped).
 */
void DBGPlatformSound(bool on) {
    if (on && !soundMuted) SOUNDPlay(); else SOUNDStop();
}

#endif
