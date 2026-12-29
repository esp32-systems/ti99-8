// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The VTech TI-99/8 emulator
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Starts at its title screen, with no cartridge needed. It runs in real time, 60 frames a second (or 50). Scroll
//      Lock stops it, in the debugger (the runtime's -debug starts it stopped), and Print Screen opens the menu. Its
//      ROMs are read from /systems/roms/ti99-8 on the storage first.
//
//      In the runtime, these options can be given too (help.txt) :
//
//          -cart <file>        The cartridge (.ti8). -load is the same
//          -boot <letter>      Choose this from the menu, once it has started
//          -type <text>        Type it. \n is ENTER, \p a second's pause, \cX CTRL X
//          -50hz, -60hz        313 lines a frame, or 262
//          -noexpansion        Without the 128K of expansion RAM
//          -ram <file>@<addr>  Put a file in physical RAM (a 24 bit hex address), after the reset
//          -speed <n>          Run at n times the speed, 1-16 ; 0 (or max) is flat out
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -dump <file>        Save the memory, registers and VRAM when it closes
//          -state <file>       Write the machine's state as text when it closes
//          -trace, -sound : ti8_testing.c
//

#include "ti99_8.h"
#include "input.h"
#include "menu.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>

static const char *cartOption = NULL,*typeOption = NULL,*bootOption = NULL,*ramOption = NULL;
static const char *screenshot = NULL,*dumpFile = NULL,*stateFile = NULL;
static int speedOption = -1,framesOption = 0,fiftyOption = -1;
static bool noExpansion = false;

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-50hz") == 0) fiftyOption = 1;
        if (strcmp(option,"-60hz") == 0) fiftyOption = 0;
        if (strcmp(option,"-noexpansion") == 0) noExpansion = true;
        if (value == NULL) continue;
        if (strcmp(option,"-cart") == 0 || strcmp(option,"-load") == 0) cartOption = value;
        if (strcmp(option,"-speed") == 0) speedOption = (strcasecmp(value,"max") == 0) ? 0 : atoi(value);
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
        if (strcmp(option,"-type") == 0) typeOption = value;
        if (strcmp(option,"-boot") == 0) bootOption = value;
        if (strcmp(option,"-ram") == 0) ramOption = value;
        if (strcmp(option,"-state") == 0) stateFile = value;
        #ifdef RUNTIME
        TI8TestOption(option,value);
        #endif
    }
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(screenshot,"wb");
    if (f == NULL) { LOG("Can't write %s",screenshot);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Load the ROMs, waiting for any that aren't there.
 *
 * @return     false if there is no hope of them.
 */
static bool _LoadROMs(void) {
    CTLSetWaiting(true);
    if (!ROMLoad("ti99-8",TI8GetROMFiles(),CTLUpdate)) return false;
    CTLSetWaiting(false);
    return TI8JoinROMs();
}

/**
 * @brief      -ram <file>@<address> : a file on the PC into physical RAM.
 *
 * @return     false if it can't be.
 */
static bool _LoadRAM(void) {
    char name[256];
    unsigned address;
    if (sscanf(ramOption,"%255[^@]@%x",name,&address) != 2) { LOG("-ram : <file>@<address>");return false; }
    FILE *f = fopen(name,"rb");
    if (f == NULL) { LOG("Can't read %s",name);return false; }
    for (int c;(c = fgetc(f)) != EOF;) TI8PhysicalPoke(address++,c);
    fclose(f);
    return true;
}

/**
 * @brief      Run the TI-99/8.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    if (!TI8Initialise()) { LOG("There isn't enough memory");return 1; }
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    _Options();
    if (!_LoadROMs()) return 1;
    TI8Reset();
    SETLoad(cartOption == NULL);
    if (fiftyOption >= 0) TI8SetFiftyHz(fiftyOption);
    if (noExpansion) TI8SetExpansion(0);
    if (speedOption >= 0) TI8SetSpeed(speedOption);
    if (cartOption != NULL && !TI8InsertCartridge(cartOption)) return 1;
    if (ramOption != NULL && !_LoadRAM()) return 1;
    if (bootOption != NULL) TI8SetBoot(bootOption[0]);
    if (typeOption != NULL) TI8Type(typeOption);
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    LOG("TI-99/8 running : Print Screen the menu, Scroll Lock the debugger");
    while (COMAppRunning()) {
        PROFILE_START();
        CTLUpdate();                                                                // Commands from control.py
        PROFILE_NEXT(PROF_CONTROL);
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the machine is stopped
        INPUpdate();
        if (framesOption > 0 && (int)TI8GetFrameCount() + 1 >= framesOption) TI8DrawNextFrame();    // (The last one's is the picture.)
        PROFILE_NEXT(PROF_MENU);
        const bool frame = TI8Update();
        _profileTime = TI8CycleCount();                                             // (TI8RunFrame() counts its own.)
        if (frame && framesOption > 0 && (int)TI8GetFrameCount() >= framesOption) break;
        COMUpdate();
        PROFILE_NEXT(PROF_UPDATE);
    }
    #ifdef RUNTIME
    TI8TestClose();
    #endif
    if (screenshot != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !TI8SaveState(dumpFile)) return 1;
    if (stateFile != NULL && !TI8WriteStateText(stateFile)) return 1;
    return 0;
}
