// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Runs a TMS9995 program on the host, for the checks (tests.py) : 64K of
//                  RAM, the program at $0100, the reset vector WP $8300 PC $0100. It runs
//                  until the CPU is idle (the program ends with IDLE), then prints the state.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      harness <program.bin> [-int1 <cycle>] [-nmi <cycle>] [-poke <addr>=<word>] [-nowait]
//                            [-cru <bit>=<value>] [<address> ...]
//
//      Prints : WP, PC, ST, the cycle count, R0-R15, the words at the addresses given, the
//      CRU bits written ($0000-$0FFF), and the interrupts taken.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

static uint8_t memory[0x10000];
static uint8_t cruIn[0x8000],cruOut[0x8000];
static bool cruWritten[0x8000];
static char taken[256];

#define CPU_READ(a)             (memory[(uint16_t)(a)])
#define CPU_WRITE(a,d)          (memory[(uint16_t)(a)] = (d))
#define CPU_CRU_IN(bit)         (cruIn[(bit) & 0x7FFF])
#define CPU_CRU_OUT(bit,v)      { cruOut[(bit) & 0x7FFF] = (v);cruWritten[(bit) & 0x7FFF] = true; }
#define CPU_ACKNOWLEDGE(level)  { char _b[8];snprintf(_b,sizeof(_b),"%d ",level);strcat(taken,_b); \
                                  if ((level) == 1) tms9995.int1 = false; }

#include "tms9995_module.h"
#include "cpu_execute.h"

int main(int argc,char *argv[]) {
    if (argc < 2) { fprintf(stderr,"harness <program.bin> ...\n");return 1; }
    FILE *f = fopen(argv[1],"rb");
    if (f == NULL) { fprintf(stderr,"Can't open %s\n",argv[1]);return 1; }
    fread(memory + 0x0100,1,0xFF00,f);
    fclose(f);
    memory[0] = 0x83;memory[1] = 0x00;memory[2] = 0x01;memory[3] = 0x00;           // Reset vector.
    int64_t int1At = -1,nmiAt = -1;
    uint16_t show[64];int showCount = 0;
    for (int i = 2;i < argc;i++) {
        if (strcmp(argv[i],"-int1") == 0) int1At = atoll(argv[++i]);
        else if (strcmp(argv[i],"-nmi") == 0) nmiAt = atoll(argv[++i]);
        else if (strcmp(argv[i],"-nowait") == 0) tms9995.autoWait = false;
        else if (strcmp(argv[i],"-poke") == 0) {
            unsigned a,w;sscanf(argv[++i],"%x=%x",&a,&w);
            memory[a & 0xFFFE] = w >> 8;memory[(a & 0xFFFE) + 1] = w & 0xFF;
        }
        else if (strcmp(argv[i],"-cru") == 0) {
            unsigned b,v;sscanf(argv[++i],"%x=%x",&b,&v);cruIn[b & 0x7FFF] = v;
        }
        else show[showCount++] = (uint16_t)strtol(argv[i],NULL,16);
    }
    CPUReset();
    uint64_t cyclesAtIdle = 0;
    for (int n = 0;n < 100000;n++) {
        if (int1At >= 0 && tms9995.totalCycles >= (uint64_t)int1At) { CPUSetInt1(true);int1At = -1; }
        if (nmiAt >= 0 && tms9995.totalCycles >= (uint64_t)nmiAt) { CPUSetNMI(true);nmiAt = -1; }
        CPUExecute(1);
        if (tms9995.idle) {                                                         // At the IDLE : stop, unless an
            cyclesAtIdle = tms9995.totalCycles;                                     // interrupt is still to come.
            if (int1At < 0 && nmiAt < 0) break;
        }
    }
    printf("WP %04X PC %04X ST %04X CY %llu\n",tms9995.wp,tms9995.pc,tms9995.st,(unsigned long long)cyclesAtIdle);
    for (int r = 0;r < 16;r++) printf("R%d %04X\n",r,(memory[tms9995.wp+2*r] << 8) | memory[tms9995.wp+2*r+1]);
    for (int i = 0;i < showCount;i++) printf("M%04X %04X\n",show[i],(memory[show[i]] << 8) | memory[show[i]+1]);
    for (int b = 0;b < 0x1000;b++) if (cruWritten[b]) printf("CRU%03X %d\n",b,cruOut[b]);
    printf("INT %s\n",taken);
    return 0;
}
