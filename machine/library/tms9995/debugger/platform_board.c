// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      platform_board.c
//      Purpose :   TMS9995 debugger : the board's screen and sound.
//      Date :      9th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The display task (core 1) asks DBGRenderLine() for each line first : while the
//      debugger is showing, it draws the grid (276 x 208 pixels) in the middle of the
//      320 x 240 display, instead of the machine.s picture.
//
// *******************************************************************************************
// *******************************************************************************************

#ifndef RUNTIME

#include "common_module.h"
#include "display_module.h"
#include "sound_module.h"
#include "tms9995_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

#define SCREEN_WIDTH    (320)
#define SCREEN_HEIGHT   (240)
#define X_ORIGIN        ((SCREEN_WIDTH - GRID_WIDTH * CELL_WIDTH) / 2)
#define Y_ORIGIN        ((SCREEN_HEIGHT - GRID_HEIGHT * CELL_HEIGHT) / 2)

static uint16_t rgb555[5];                                                          // The colours, as the display wants them.

/**
 * @brief      Draw a line of the debugger's screen, if it is showing. Called by the display
 *             task on core 1 for each line.
 *
 * @param[in]  line  Line 0-239
 * @param      rgb   320 RGB555 colours
 *
 * @return     true if it drew it (else the machine's line is shown).
 */
bool KEEPINRAM(DBGRenderLine)(int line,uint16_t *rgb) {
    if (!dbg.showing) return false;
    uint16_t paper = rgb555[DBG_BACKGROUND];
    for (int i = 0;i < SCREEN_WIDTH;i++) rgb[i] = paper;
    int y = line - Y_ORIGIN;
    if (y < 0 || y >= GRID_HEIGHT * CELL_HEIGHT) return true;
    int row = y / CELL_HEIGHT,pixelRow = y % CELL_HEIGHT;
    uint16_t *out = rgb + X_ORIGIN + dbgRowShift[row];
    for (int col = 0;col < GRID_WIDTH;col++,out += CELL_WIDTH) {
        DBGCELL *cell = &dbgGrid[row][col];
        uint16_t ink = rgb555[cell->colours >> 4],back = rgb555[cell->colours & 15];
        const uint8_t *glyph = debuggerFont + (cell->character - 0x20) * 5;
        for (int x = 0;x < CELL_WIDTH;x++) {
            bool set = (x < 5 && pixelRow < 7 && (glyph[x] & (1 << pixelRow)) != 0);
            out[x] = set ? ink : back;
        }
    }
    return true;
}

/**
 * @brief      Draw through the display task.
 */
void DBGPlatformStart(void) {
    for (int i = 0;i < 5;i++) {                                                     // 0xRGB, 4 bits -> 5 bits each.
        int c = dbgColours[i],r = (c >> 8) & 15,g = (c >> 4) & 15,b = c & 15;
        rgb555[i] = (((r << 1) | (r >> 3)) << 10) | (((g << 1) | (g >> 3)) << 5) | ((b << 1) | (b >> 3));
    }
    DSPSetLineOverride(DBGRenderLine);
}

/**
 * @brief      Sound on (running) or off (stopped) : the sound stops with the CPU.
 */
void DBGPlatformSound(bool on) {
    SNDMute(!on);
}

#endif
