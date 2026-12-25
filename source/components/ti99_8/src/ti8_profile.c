// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_profile.c
//      Purpose :   A clock for timing the parts of the main loop (control.py's cores).
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board it is the CPU's own count of cycles, which costs nothing to read. The PC has none,
//      so it is nanoseconds, from the microsecond clock.
//

#include "ti8_module.h"
#ifdef RUNTIME
uint32_t TI8CycleCount(void) { return (uint32_t)(COMClockMicroseconds() * 1000); }
uint32_t TI8CycleRate(void) { return 1000000000; }
#else
#include "esp_cpu.h"
#include "esp_private/esp_clk.h"
uint32_t TI8CycleCount(void) { return esp_cpu_get_cycle_count(); }
uint32_t TI8CycleRate(void) { return esp_clk_cpu_freq(); }
#endif
