// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_cpu.c
//      Purpose :   The TMS9995, compiled with the TI-99/8's memory and CRU.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "ti8_local.h"

#define CPU_READ(a)             MEMReadFast((uint16_t)(a))
#define CPU_WRITE(a,d)          MEMWriteFast((uint16_t)(a),(uint8_t)(d))
#define CPU_PEEK(a)             MEMPeek((uint16_t)(a))
#define CPU_CRU_IN(bit)         (((bit) < 32) ? T9901Read(bit) : true)
#define CPU_CRU_OUT(bit,value)  _CRUWrite((bit),(value) != 0)
#define CPU_TRAP(pc)            (ti8Trace[ti8TraceNext++ & 63] = (pc),(mem.protectPages != 0 || mem.resetRequest) ? MEMTrap(pc) : false)

uint16_t ti8Trace[64];
uint32_t ti8TraceNext = 0;

/**
 * @brief      A CRU bit written : the 9901's, or one that ti8_memory.c decodes.
 */
static inline void _CRUWrite(uint16_t bit,bool value) {
    if (bit < 32) T9901Write(bit,value); else MEMCRUWrite(bit,value);
}

#define CPU_NO_CHIP_RAM                                                             // (It is an MP9537.)
#include "cpu_execute.h"

int TI8Execute(int cycles) { return CPUExecute(cycles); }
