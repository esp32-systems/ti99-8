// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_machine.c
//      Purpose :   The TI-99/8 : setting it up, and running a frame.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Time is the TMS9995's CLKOUT cycles, a quarter of its 10.738635MHz crystal. A frame is 262 lines and there are 60
//      a second (the TMS9118), or 313 and 50 (the TMS9129). The CPU runs for a line, and then everything else does it. The
//      VDP's 240 lines of picture and border are the first 240.
//

#include <stdlib.h>
#include <string.h>
#include "ti8_local.h"
#include "vdp_module.h"
#include "vdp_module_local.h"
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif

static int fiftyHz = 0,expansion = 1;
static uint32_t frameCount = 0;
static int line = 0;                                                                // Of this frame
static uint64_t frameStart = 0;                                                     // In cycles
static int32_t lineDebt = 0;                                                        // Cycles owed to the line, * 256
static uint64_t lineEnd = 0;                                                        // When this one does
static bool inLine = false;                                                         // The debugger stopped it in one
uint64_t ti8BusyMicroseconds = 0;
uint64_t ti8Profile[PROF_COUNT];

uint32_t TI8GetFrameCount(void) { return frameCount; }

bool TI8Initialise(void) {
    #ifdef CPU_DEBUGGER
    static const DBGMACHINE machine = { TI8Peek,TI8RunCPU,TI8StepCPU,TI8Reset,TI8GetDebugInfo };
    DBGSetMachine(&machine);
    #endif
    TI8ClearDisplay();
    return true;
}

static int _Lines(void) { return fiftyHz ? 313 : 262; }
static int _LinesASecond(void) { return fiftyHz ? 313 * 50 : 262 * 60; }

/**
 * @brief      Power off and on. The ROMs must be there.
 */
void TI8Reset(void) {
    static bool started = false;
    if (!started) {
        started = true;
        VIDInitialise();
        GROMInitialise();
        HEXInitialise();
        CARTInitialise();
        SPCInitialise(_LinesASecond());
    }
    MEMSetExpansion(expansion);
    MEMReset(true);
    T9901Reset();
    GROMReset();
    HEXReset();
    SPCSetLines(_LinesASecond());
    SPCReset();
    CARTReset();
    VIDReset();
    AUDReset();
    CPUReset();
    TYPReset();
    line = 0;lineDebt = 0;inLine = false;frameStart = 0;
}

void TI8SetFiftyHz(int on) { fiftyHz = on;TI8Reset(); }
int TI8GetFiftyHz(void) { return fiftyHz; }
void TI8SetExpansion(int on) { expansion = on;TI8Reset(); }
int TI8GetExpansion(void) { return expansion; }

uint8_t TI8Peek(uint16_t address) { return MEMPeek(address); }
void TI8Poke(uint16_t address,uint8_t data) { MEMWrite(address,data); }
uint8_t TI8PhysicalPeek(uint32_t address) { return MEMPhysicalPeek(address); }
void TI8PhysicalPoke(uint32_t address,uint8_t data) { MEMPhysicalPoke(address,data); }
int TI8GetText(int row,char *text) { return VIDScreenText(row,text); }

// *******************************************************************************************
//
//                                          Running
//
// *******************************************************************************************

/**
 * @brief      One instruction.
 */
void TI8StepCPU(void) {
    #ifdef RUNTIME
    if (ti8Testing) TI8TestInstruction();
    #endif
    TI8Execute(1);
}

/**
 * @brief      Run the CPU until a time.
 */
void KEEPINRAM(TI8RunCPU)(uint64_t until) {
    #ifdef RUNTIME
    while (ti8Testing && tms9995.totalCycles < until) TI8StepCPU();
    #endif
    while (tms9995.totalCycles < until) TI8Execute((int)(until - tms9995.totalCycles));
}

/**
 * @brief      Run the CPU for a line, and do the line. (In the debugger, it may not get that far.)
 *
 * @return     true if it was the last of a frame.
 */
static bool _RunLine(bool draw) {
    if (!inLine) {
        inLine = true;
        lineDebt += (int32_t)(((int64_t)TI8_CLOCK_HZ << 8) / _LinesASecond());
        lineEnd = tms9995.totalCycles + (lineDebt >> 8);
    }
    const uint64_t start = lineEnd - (lineDebt >> 8);
    #ifdef CPU_DEBUGGER
    DBGExecute(lineEnd);
    if (!inLine) return true;                                                       // It was reset
    #else
    TI8RunCPU(lineEnd);
    #endif
    if (tms9995.totalCycles < lineEnd) return false;
    inLine = false;
    const int cycles = (int)(tms9995.totalCycles - start);
    lineDebt -= cycles << 8;
    T9901Clock(cycles);
    T9901SetInput(1,MEMViolation());
    VIDEndLine(line,draw);
    SPCEndLine();
    AUDRun(cycles);
    if (++line < _Lines()) return false;
    line = 0;frameStart = tms9995.totalCycles;
    T9901ScanKeyboard();
    TYPFrame();
    return true;
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  Draw the picture it made
 *
 * @return     true, as there is always something to run.
 */
bool TI8RunFrame(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    const uint64_t start = COMClockMicroseconds();
    PROFILE_START();
    while (!_RunLine(draw) && COMAppRunning()) {}
    frameCount++;
    PROFILE_NEXT(PROF_MACHINE);
    #ifdef CPU_DEBUGGER
    if (DBGIsShowing()) draw = false;                                               // (It has just stopped.)
    #endif
    if (draw) TI8DrawPicture();
    PROFILE_NEXT(PROF_VIDEO);
    ti8BusyMicroseconds += COMClockMicroseconds() - start;
    return true;
}

// *******************************************************************************************
//
//                              For the debugger, and for tests
//
// *******************************************************************************************

/**
 * @brief      The debugger's lines that are the machine's.
 *
 * @param[in]  item   0-5
 * @param      name   Its name
 * @param      value  What it is, 8 characters at most
 */
void TI8GetDebugInfo(int item,const char **name,char *value) {
    switch (item) {
        case 0: *name = "FRM";sprintf(value,"%u",(unsigned)(frameCount % 100000000));break;
        case 1: *name = "LIN";sprintf(value,"%d",line);break;
        case 2: *name = "FCY";sprintf(value,"%u",(unsigned)(tms9995.totalCycles - frameStart) % 100000000);break;
        case 3: *name = "MOD";strcpy(value,mem.crus ? "4A" : "NATIVE");break;
        case 4: *name = "VAD";sprintf(value,"%04X",(unsigned)(vdp.address & 0x3FFF));break;
        case 5: *name = "GRM";sprintf(value,"%04X",gromLibrary[GROM_SYSTEM].address);break;
    }
}

/**
 * @brief      Save the DRAM and expansion RAM, the SRAM, the map, the VRAM, the picture's pixels and the CPU's
 *             registers.
 *
 * @return     false if they can't be.
 */
bool TI8SaveState(const char *fileName) {
    FILE *f = fopen(fileName,"wb");
    if (f == NULL) return false;
    fwrite(mem.dram,sizeof(mem.dram),1,f);fwrite(mem.sram,sizeof(mem.sram),1,f);fwrite(mem.map,sizeof(mem.map),1,f);
    fwrite(vdpVRAM,0x4000,1,f);
    TI8WritePicture(f);
    fwrite(&tms9995.pc,2,1,f);fwrite(&tms9995.wp,2,1,f);fwrite(&tms9995.st,2,1,f);fwrite(&tms9995.totalCycles,8,1,f);
    return fclose(f) == 0;
}

/**
 * @brief      Write the machine's state as text, for source/tests/runtests.py.
 *
 * @return     false if it can't be.
 */
bool TI8WriteStateText(const char *fileName) {
    FILE *f = fopen(fileName,"w");
    if (f == NULL) return false;
    fprintf(f,"PC %04X\nWP %04X\nST %04X\nCRUS %d\nPTGEN %d\nCYCLES %llu\n",tms9995.pc,tms9995.wp,tms9995.st,
            mem.crus,mem.ptgen,(unsigned long long)tms9995.totalCycles);
    for (int i = 0;i < 16;i++) fprintf(f,"MAP%X %08X\n",i,(unsigned)mem.map[i]);
    for (int i = 0;i < SRAM_SIZE;i += 2) fprintf(f,"SRAM%03X %02X%02X\n",i,mem.sram[i],mem.sram[i+1]);
    for (int i = 0;i < 8;i++) fprintf(f,"VR%d %02X\n",i,VIDGetRegister(i));
    fprintf(f,"TRACE");
    for (int i = 0;i < 64;i++) fprintf(f," %04X",ti8Trace[(ti8TraceNext + i) & 63]);
    fprintf(f,"\n");
    for (int i = 0;i < GROM_LIBRARIES;i++) fprintf(f,"GROM%d %04X\n",i,gromLibrary[i].address);
    char text[48];
    for (int i = 0;i < 24;i++) { VIDScreenText(i,text);fprintf(f,"ROW%02d %s\n",i,text); }
    for (int i = 0;i < 4;i++) fprintf(f,"SOUND%d %03X %X\n",i,i < 3 ? SN76GetTone(i) : 0,SN76GetVolume(i));
    fprintf(f,"SPEECH %d %u\n",TMS52Talking() ? 1 : 0,(unsigned)TMS52Frames());
    return fclose(f) == 0;
}
