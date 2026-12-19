// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The TI-99/8 application : the TMS9995 with the memory (memory.c), the
//                  9901 and keyboard (tms9901.c), the GROMs (grom.c), the VDP and the sound
//                  chip (video.c), run a scan line at a time at the TI-99/8's speed, with
//                  the debugger (F6). It logs the speed it reaches and how much it could.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>

#include <stdio.h>
#include <stdlib.h>

#include "machine.h"

#define CPU_READ(a)             MEMReadFast((uint16_t)(a))
#define CPU_WRITE(a,d)          MEMWriteFast((uint16_t)(a),(uint8_t)(d))
#define CPU_PEEK(a)             MEMPeek((uint16_t)(a))
#define CPU_CRU_IN(bit)         (((bit) < 32) ? T9901Read(bit) : true)
#define CPU_CRU_OUT(bit,value)  CRUWrite((bit),(value) != 0)
#define CPU_TRAP(pc)            (pcTrace[pcTraceNext++ & 63] = (pc),                                    \
                                    (mem.protectPages != 0 || mem.resetRequest) ? MEMTrap(pc) : false)

static uint16_t pcTrace[64];                                                        // The last 64 instructions (-state).
static uint32_t pcTraceNext = 0;

/**
 * @brief      A CRU bit written : the 9901, or the bits memory.c decodes.
 */
static inline void CRUWrite(uint16_t bit,bool value) {
    if (bit < 32) T9901Write(bit,value); else MEMCRUWrite(bit,value);
}

#include "cpu_execute.h"

/**
 * @brief      Power on : the memory cleared, the chips reset, the CPU from ROM0's reset vector.
 */
static void ResetMachine(void) {
    MEMReset(true);
    T9901Reset();
    GROMReset();
    HEXReset();
    SPCReset();
    CARTReset();
    VIDReset();
    CPUReset();
}

/**
 * @brief      -state <file> : the machine's state at the end, for the checks (scripts/test.py).
 */
static void WriteState(const char *fileName) {
    FILE *f = fopen(fileName,"w");
    if (f == NULL) return;
    fprintf(f,"PC %04X\nWP %04X\nST %04X\nCRUS %d\nPTGEN %d\nCYCLES %llu\n",tms9995.pc,tms9995.wp,tms9995.st,
            mem.crus,mem.ptgen,(unsigned long long)tms9995.totalCycles);
    for (int i = 0;i < 16;i++) fprintf(f,"MAP%X %08X\n",i,(unsigned)mem.map[i]);
    for (int i = 0;i < SRAM_SIZE;i += 2) fprintf(f,"SRAM%03X %02X%02X\n",i,mem.sram[i],mem.sram[i+1]);
    for (int i = 0;i < 8;i++) fprintf(f,"VR%d %02X\n",i,VIDGetRegister(i));
    fprintf(f,"TRACE");
    for (int i = 0;i < 64;i++) fprintf(f," %04X",pcTrace[(pcTraceNext + i) & 63]);
    fprintf(f,"\n");
    for (int i = 0;i < GROM_LIBRARIES;i++) fprintf(f,"GROM%d %04X\n",i,gromLibrary[i].address);
    char text[48];
    for (int i = 0;i < 24;i++) { VIDScreenText(i,text);fprintf(f,"ROW%02d %s\n",i,text); }
    for (int i = 0;i < 4;i++) fprintf(f,"SOUND%d %03X %X\n",i,i < 3 ? SN76GetTone(i) : 0,SN76GetVolume(i));
    fprintf(f,"SPEECH %d %u\n",TMS52Talking() ? 1 : 0,(unsigned)TMS52Frames());
    fclose(f);
}

//
//      -type <text> : keys pressed, one at a time, from 3s after the start ; "\n" is ENTER,
//      "\p" a second's pause.
//      Each is held for 6 frames, then up for 6 (45 after ENTER) ; SHIFT goes down first.
//
static const char *typing = NULL;
static int typeTimer = 180;
static char typeBuffer[4096];                                                       // control.py's TYPE.

/**
 * @brief      Type text, as -type (control.py's TYPE) : false if still typing, or too long.
 */
bool MACHType(const char *text) {
    if (MACHIsTyping() || strlen(text) >= sizeof(typeBuffer)) return false;
    strcpy(typeBuffer,text);
    typing = typeBuffer;typeTimer = 1;
    return true;
}

/**
 * @return     true while there is still text to type.
 */
bool MACHIsTyping(void) {
    return typing != NULL && *typing != '\0';
}

static void TypeNext(void) {
    static int column = -1,bit = 0,stage = 0;                                       // Stage 1 : SHIFT down, 2 : the key.
    static bool shift = false,enter = false,control = false;
    if (stage == 1) { T9901ForceKeys(column,(uint16_t)(1 << bit));stage = 2;typeTimer = 6;return; }
    if (stage == 2) {                                                               // Let go.
        T9901ForceKeys(column,0);T9901ForceKeys(0,0);
        stage = 0;typeTimer = enter ? 45 : 6;return;
    }
    if (typing == NULL || *typing == '\0') return;
    char ch = *typing++;
    if (ch == '\\' && *typing == 'p') { typing++;typeTimer = 60;return; }       // \p : a second's pause.
    if (ch == '\\' && *typing == 'n') { ch = '\n';typing++; }
    control = false;
    if (ch == '\\' && *typing == 'c' && typing[1] != '\0') {                       // \c : CTRL and the next key.
        control = true;ch = (char)tolower((unsigned char)typing[1]);typing += 2;
    }
    if (!T9901FindKey(ch,&column,&bit,&shift)) return;
    enter = (ch == '\n');
    if (shift || control) {                                                         // SHIFT or CTRL first.
        T9901ForceKeys(0,(uint16_t)((shift ? 1 << 7 : 0) | (control ? 1 << 8 : 0)));stage = 1;typeTimer = 2;return;
    }
    T9901ForceKeys(column,(uint16_t)(1 << bit));
    stage = 2;typeTimer = 6;
}

//
//      -boot <letter> : past the title screen, then the menu's [A]-[D] (or a cartridge's) chosen,
//      each when the screen shows it ; -type's text waits until then.
//
static char bootChoice = 0;                                                         // The letter, 0 if none.
static int bootStage = 0,bootWait = 0;                                              // 1 title, 2 menu, 3 the wait, 4 done.
static const char *bootTyping = NULL;                                               // -type's text, held back.

static bool ScreenShows(const char *find) {
    char text[80];
    for (int i = 0;i < 24;i++) {
        VIDScreenText(i,text);
        if (strstr(text,find) != NULL) return true;
    }
    return false;
}

static void BootNext(void) {
    if (bootStage == 0 || bootStage == 4 || MACHIsTyping()) return;
    if (bootWait > 0) { bootWait--;return; }
    char line[8];
    snprintf(line,sizeof(line),"[%c] FOR",bootChoice);
    if (bootStage == 1 && ScreenShows("PRESS ANY KEY")) {                          // The title : a key.
        MACHType(" ");bootStage = 2;
    } else if (bootStage == 2 && ScreenShows(line)) {                               // The menu is up : a second, as
        bootStage = 3;bootWait = 60;                                                // it takes keys a little after.
    } else if (bootStage == 3) {                                                    // The choice, then -type's text.
        snprintf(typeBuffer,sizeof(typeBuffer),"%c\\p\\p%s",tolower((unsigned char)bootChoice),
                 bootTyping != NULL ? bootTyping : "");
        typing = typeBuffer;typeTimer = 1;bootStage = 4;
    }
}

static int speed = 100;                                                             // Percent of the real speed.

/**
 * @brief      -load <file>@<address> : a file into physical memory (hex, 24 bit), after the
 *             reset : RAM only (the DRAM, the expansion RAM).
 */
static void LoadBinary(const char *argument) {
    char name[FS_MAXFILENAMESIZE];
    const char *at = strrchr(argument,'@');
    if (at == NULL || at == argument || (size_t)(at - argument) >= sizeof(name)) { LOG("-load %s : <file>@<address>",argument);return; }
    memcpy(name,argument,at - argument);name[at - argument] = '\0';
    uint32_t address = (uint32_t)strtoul(at + 1,NULL,16);
    int32_t handle = FSOpen(name);
    if (handle < 0) { LOG("-load : can't open %s",name);return; }
    uint8_t buffer[512];
    int32_t n,total = 0;
    while ((n = FSRead(handle,buffer,sizeof(buffer))) > 0) {
        for (int i = 0;i < n;i++) MEMPhysicalPoke((address + total + i) & 0xFFFFFF,buffer[i]);
        total += n;
    }
    FSClose(handle);
    LOG("-load : %s, %d bytes at $%06X",name,(int)total,(unsigned)address);
}

void MACHReset(void) {
    ResetMachine();
}

void MACHSetSpeed(int percent) {
    speed = percent;
}

int MAINPROGRAM(int argc,char *argv[]) {
    const char *stateFile = NULL;
    const char *cartDirectory = "ti99_8";                                           // The loader's : ti99_8 if it is
    int32_t dir = FSOpenDirectory((char *)cartDirectory);                           // there, else the top.
    if (dir >= 0) FSCloseDirectory(dir); else cartDirectory = "";
    bool expansion = true,fiftyHz = false,mute = false;
    for (int i = 1;i < argc;i++) {
        if (strcmp(argv[i],"-mute") == 0) mute = true;                              // -mute : the sound off
        if (strcmp(argv[i],"-cartdir") == 0 && i+1 < argc) cartDirectory = argv[i+1];// -cartdir <dir> : the loader's
        if (strcmp(argv[i],"-speed") == 0 && i+1 < argc) {                          // -speed <percent>
            speed = atoi(argv[i+1]);
            if (speed < 10 || speed > 1000) speed = 100;
        }
        if (strcmp(argv[i],"-noexpansion") == 0) expansion = false;                  // -noexpansion : 64K DRAM only
        if (strcmp(argv[i],"-state") == 0 && i+1 < argc) stateFile = argv[i+1];      // -state <file> : at the end
        if (strcmp(argv[i],"-50hz") == 0) fiftyHz = true;                            // -50hz : the TMS9129
        if (strcmp(argv[i],"-type") == 0 && i+1 < argc) typing = argv[i+1];          // -type <text> : keys to press
        if (strcmp(argv[i],"-boot") == 0 && i+1 < argc) {                           // -boot <letter> : the menu's choice
            bootChoice = (char)toupper((unsigned char)argv[i+1][0]);
            if (bootChoice < 'A' || bootChoice > 'Z') bootChoice = 0; else bootStage = 1;
        }
    }
    if (bootStage != 0) { bootTyping = typing;typing = NULL; }                      // -type after -boot's choice.
    VIDInitialise(fiftyHz);                                                         // The picture and the sound.
    SNDInitialise();                                                                // The sound output
    KBDInitialise();                                                                // The keyboard
    HIDInitialise();                                                                // The mouse and gamepads
    DSPInitialise();                                                                // Start drawing the video.
    LOG("TI-99/8 : stages 5-9 : the 9901, the keyboard, the VDP, the GROMs and the sound.");
    MEMSetExpansion(expansion);
    GROMInitialise();
    HEXInitialise();
    SPCInitialise(VIDFrameLines() * (fiftyHz ? 50 : 60));
    CARTInitialise();
    for (int i = 1;i < argc-1;i++) {                                                // -cart <file.ti8>
        if (strcmp(argv[i],"-cart") != 0) continue;
        const char *error = CARTLoad(argv[i+1]);
        if (error != NULL) LOG("Cartridge %s : %s",argv[i+1],error); else LOG("Cartridge : %s",CARTTitle());
    }
    #if __has_include("bootcart.h")                                                 // A cartridge built in, for the
    #include "bootcart.h"                                                           // board (not in git : made by hand).
    if (argc == 0) {
        const char *error = CARTLoadImage(bootCartridge,sizeof(bootCartridge),"Built in");
        if (error != NULL) LOG("Built in cartridge : %s",error); else LOG("Cartridge : %s",CARTTitle());
    }
    #endif
    ResetMachine();
    for (int i = 1;i < argc-1;i++) if (strcmp(argv[i],"-load") == 0) LoadBinary(argv[i+1]);
    MENUInitialise(cartDirectory,mute);
    MENUSetSpeed(speed);
    #ifdef CPU_DEBUGGER
    DBGSetResetHandler(ResetMachine);                                               // F1 resets everything.
    #endif
    int lines = VIDFrameLines();
    int32_t lineCycles = (int32_t)(((int64_t)CPU_CLOCK_HZ << 8) / (lines * (fiftyHz ? 50 : 60)));   // * 256
    int32_t lineDebt = 0;                                                           // Cycles owed to this line, * 256.
    int line = 0;
    uint32_t lastClock = COMClock();
    int32_t budget = 0;
    uint32_t reportTime = COMClock();                                               // Every 5s, the speed (the log).
    uint64_t reportCycles = tms9995.totalCycles,busyMicroseconds = 0;
    while (COMAppRunning()) {
        uint32_t now = COMClock();                                                  // Cycles for the time passed.
        int32_t perMs = CPU_CLOCK_KHZ * speed / 100;                                // At the speed chosen.
        budget += (now - lastClock) * perMs;
        lastClock = now;
        if (budget > 20 * perMs) budget = 20 * perMs;                               // No catching up after a stall.
        CTLUpdate();                                                                // control.py's commands.
        if (MENUUpdate() || CTLIsPaused()) budget = 0;                              // The menu is up, or paused : stopped.
        uint64_t start = COMClockMicroseconds();
        while (budget > 0 && COMAppRunning()) {                                     // A line at a time.
            lineDebt += lineCycles;
            int run = CPUExecute(lineDebt >> 8);
            lineDebt -= run << 8;
            budget -= run;
            T9901Clock(run);
            T9901SetInput(1,MEMViolation());
            VIDEndLine(line);
            SPCEndLine();
            if (++line == lines) {                                                  // A frame : the keys.
                line = 0;
                tms9995.frameCycles = tms9995.totalCycles;                          // (The debugger's CY.)
                T9901ScanKeyboard();
                BootNext();
                if (typing != NULL && --typeTimer <= 0) TypeNext();
            }
        }
        busyMicroseconds += COMClockMicroseconds() - start;
        COMUpdate();                                                                // Display, USB, keys.
        if (COMClock() - reportTime >= 5000) {
            uint32_t ms = COMClock() - reportTime;
            uint64_t cycles = tms9995.totalCycles - reportCycles;
            LOG("TMS9995 at %u kHz (needs %u) : %u%% busy, could reach %u kHz",
                    (unsigned)(cycles / ms),(unsigned)(CPU_CLOCK_KHZ * speed / 100),(unsigned)(busyMicroseconds / 10 / ms),
                    (unsigned)(busyMicroseconds ? cycles * 1000 / busyMicroseconds : 0));
            reportTime += ms;reportCycles = tms9995.totalCycles;busyMicroseconds = 0;
        }
    }
    if (stateFile != NULL) WriteState(stateFile);
    return 0;
}
