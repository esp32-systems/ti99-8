// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   TMS9995 debugger : keys, running, stopping, stepping and breakpoints.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Modelled on the Neo6502 emulator's debugger (documents/library/debugspec.md), on
//      the board and in the runtime. Running, the CPU runs at full speed : it stops before
//      the instruction at the breakpoint or the step over address (tms9995.breakA / B, so
//      nothing is written into memory : ROM and mapped memory alike), setting
//      tms9995.breakHit. F6 is checked between calls
//      of CPUExecute(). While stopped, CPUExecute() waits here (keeping the display, USB
//      and keys going) until it is told to step or run.
//
// *******************************************************************************************
// *******************************************************************************************

#include "common_module.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"
#include "tms9995_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

DEBUGGERSTATE dbg = {
    .running = true,
    .breakpoint = -1,                                                               // None.
    .stepBreakpoint = -1
};

static bool startStopped = false,started = false;
static volatile bool stopRequest = false;                                          // DBGStop() : stop at the next call.
static void (*resetHandler)(void) = CPUReset;                                       // What F1 does.

/**
 * @brief      Set what F1 does : resetting the whole machine, not just the CPU.
 *
 * @param[in]  handler  The function, NULL for CPUReset().
 */
void DBGSetResetHandler(void (*handler)(void)) {
    resetHandler = (handler != NULL) ? handler : CPUReset;
}
static bool stepRequest = false,resetRequest = false;
static uint32_t lastKeyCheck,lastDraw;

/**
 * @brief      Start stopped, in the debugger, rather than running.
 */
void DBGStartStopped(void) {
    startStopped = true;
}

/**
 * @brief      Stop, into the debugger, the next time the CPU runs (as F6 does).
 */
void DBGStop(void) {
    stopRequest = true;
}

// *******************************************************************************************
//
//                                      Breakpoints
//
// *******************************************************************************************

/**
 * @brief      Arm the breakpoint and the step over address : the CPU stops before running
 *             the instruction at either.
 */
static void Arm(void) {
    tms9995.breakA = dbg.breakpoint;
    tms9995.breakB = dbg.stepBreakpoint;
}

/**
 * @brief      Disarm them.
 */
static void Disarm(void) {
    tms9995.breakA = tms9995.breakB = -1;
}

// *******************************************************************************************
//
//                                  Running and stopping
//
// *******************************************************************************************

/**
 * @brief      Draw the screen, now.
 */
static void Redraw(void) {
    DBGDrawScreen();
    lastDraw = COMClock();
}

/**
 * @brief      Stop : the breakpoints out of memory, sound off, the screen showing the PC.
 */
static void Stop(void) {
    Disarm();
    dbg.running = false;
    dbg.stepBreakpoint = -1;
    dbg.codeAddress = CPU_PC;
    DBGPlatformSound(false);
    Redraw();                                                                       // Drawn before it is shown.
    dbg.showing = true;
}

/**
 * @brief      Run one instruction (and an interrupt taken after it), with the breakpoints
 *             off.
 *
 * @return     Cycles
 */
static int StepOne(void) {
    tms9995.breakEnabled = false;
    int cycles = CPUExecuteInstructions(1);
    tms9995.breakEnabled = true;
    return cycles;
}

/**
 * @brief      Start running (F5, or stepping over a call). If the PC is on a breakpoint,
 *             that instruction is run first, then the breakpoints are armed.
 *
 * @return     Cycles run getting off the breakpoint.
 */
static int Run(void) {
    int cycles = 0;
    uint16_t pc = CPU_PC;
    if (pc == dbg.breakpoint || pc == dbg.stepBreakpoint) cycles = StepOne();     // On one : off it first.
    Arm();
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformSound(true);
    return cycles;
}

// *******************************************************************************************
//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};
static bool wasDown[256];
static bool runRequest = false;

/**
 * @brief      Check the keys (at most once a millisecond), acting on those that have gone
 *             down : the keyboard state, as USB key codes, on the board and in the runtime.
 */
static void Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256];                                                                 // The keys down, by USB code.
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    #define PRESSED(k)  (keys[k] && !wasDown[k])
    bool changed = false;
    if (PRESSED(KEY_F1)) resetRequest = true;                                       // F1 : reset
    if (!dbg.running) {
        for (int i = 0;i < 16;i++) {                                                // Hex digits into the code address,
            if (PRESSED(hexKeys[i])) {                                              // with SHIFT or CTRL the data address.
                bool data = KBDIsKeyDown(KBD_MODIFIER);
                uint16_t *a = data ? &dbg.dataAddress : &dbg.codeAddress;
                *a = (uint16_t)((*a << 4) | i);
                changed = true;
            }
        }
        if (PRESSED(KEY_F2)) { dbg.codeAddress = CPU_PC;changed = true; }       // F2 : back to the PC
        if (PRESSED(KEY_F5)) runRequest = true;                                     // F5 : run
        if (PRESSED(KEY_F7)) stepRequest = true;                                    // F7 : step
        if (PRESSED(KEY_F8)) {                                                      // F8 : step over a call
            dbg.stepBreakpoint = DBGStepOverAddress(CPU_PC);
            if (dbg.stepBreakpoint < 0) stepRequest = true; else runRequest = true;
        }
        if (PRESSED(KEY_F9)) {                                                      // F9 : the breakpoint here, or
            dbg.breakpoint = (dbg.breakpoint == dbg.codeAddress) ? -1 : dbg.codeAddress;   // none if it was here.
            changed = true;
        }
        bool showing = !keys[KEY_TAB];                                              // TAB held : the display.
        if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    } else {
        if (PRESSED(KEY_F6)) Stop();                                                // F6 : stop
    }
    for (int i = 0;i < 256;i++) wasDown[i] = keys[i];
    if (changed) Redraw();
}

// *******************************************************************************************
//
//                                      CPUExecute()
//
// *******************************************************************************************

/**
 * @brief      CPUExecute(), under the debugger.
 *
 * @param[in]  cycles  Cycles to run
 *
 * @return     Cycles run. When stopped it waits here, so it can return having run nothing
 *             only if the application has been closed, or when it stops.
 */
int DBGExecute(int cycles) {
    if (!started) {                                                                 // First time : set up, stopping if -debug.
        started = true;
        tms9995.breakEnabled = true;
        DBGPlatformStart();
        if (startStopped) Stop();
    }
    Keys();
    if (stopRequest) {                                                              // DBGStop()
        stopRequest = false;
        if (dbg.running) Stop();
    }
    int done = 0;
    while (true) {
        if (resetRequest) {                                                         // F1
            resetRequest = false;
            bool wasRunning = dbg.running;
            Disarm();
            (*resetHandler)();
            dbg.codeAddress = CPU_PC;
            if (wasRunning) Arm(); else Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {                                                           // F5, F8 on a call
            runRequest = false;
            done += Run();
            break;
        }
        if (stepRequest) {                                                          // F7, F8 not on a call
            stepRequest = false;
            done += StepOne();
            dbg.codeAddress = CPU_PC;
            Redraw();
            return done;
        }
        if (!COMAppRunning()) return cycles;                                        // Closed : let the application end.
        COMUpdate();                                                                // Display, USB, keys.
        Keys();
        if (COMClock() - lastDraw >= 100) Redraw();                                 // Keep the cycle count etc. current.
    }
    done += CPUExecuteInstructions(cycles);                                         // Full speed.
    if (tms9995.breakHit) {                                                         // Stopped at a breakpoint.
        tms9995.breakHit = false;
        Stop();
    }
    return done;
}
