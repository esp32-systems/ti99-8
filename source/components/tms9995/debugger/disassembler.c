// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      disassembler.c
//      Purpose :   TMS9995 disassembler, for the debugger.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      TI's syntax, in lower case : registers r0-r15, hex as >1234. Opcodes that are not
//      instructions (the MID codes) are shown as data.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "common_module.h"
#include "tms9995_module.h"
#include "cpu_debugger.h"
#include "debugger_local.h"

typedef struct {
    uint16_t opcode,mask;
    const char *name;
    char format;                                                                    // See Operands().
} OPCODE;

//
//      D two general operands   R general, register        X general, XOP number
//      K general, CRU count     S general                  J jump target
//      C CRU displacement       H register, shift count    I register, immediate
//      W register               M immediate                N none
//
static const OPCODE opcodes[] = {
    { 0xA000,0xF000,"a",'D' },   { 0xB000,0xF000,"ab",'D' },  { 0x8000,0xF000,"c",'D' },
    { 0x9000,0xF000,"cb",'D' },  { 0x6000,0xF000,"s",'D' },   { 0x7000,0xF000,"sb",'D' },
    { 0xE000,0xF000,"soc",'D' }, { 0xF000,0xF000,"socb",'D' },{ 0x4000,0xF000,"szc",'D' },
    { 0x5000,0xF000,"szcb",'D' },{ 0xC000,0xF000,"mov",'D' }, { 0xD000,0xF000,"movb",'D' },
    { 0x2000,0xFC00,"coc",'R' }, { 0x2400,0xFC00,"czc",'R' }, { 0x2800,0xFC00,"xor",'R' },
    { 0x3800,0xFC00,"mpy",'R' }, { 0x3C00,0xFC00,"div",'R' }, { 0x2C00,0xFC00,"xop",'X' },
    { 0x3000,0xFC00,"ldcr",'K' },{ 0x3400,0xFC00,"stcr",'K' },
    { 0x0400,0xFFC0,"blwp",'S' },{ 0x0440,0xFFC0,"b",'S' },   { 0x0480,0xFFC0,"x",'S' },
    { 0x04C0,0xFFC0,"clr",'S' }, { 0x0500,0xFFC0,"neg",'S' }, { 0x0540,0xFFC0,"inv",'S' },
    { 0x0580,0xFFC0,"inc",'S' }, { 0x05C0,0xFFC0,"inct",'S' },{ 0x0600,0xFFC0,"dec",'S' },
    { 0x0640,0xFFC0,"dect",'S' },{ 0x0680,0xFFC0,"bl",'S' },  { 0x06C0,0xFFC0,"swpb",'S' },
    { 0x0700,0xFFC0,"seto",'S' },{ 0x0740,0xFFC0,"abs",'S' }, { 0x0180,0xFFC0,"divs",'S' },
    { 0x01C0,0xFFC0,"mpys",'S' },
    { 0x1000,0xFF00,"jmp",'J' }, { 0x1100,0xFF00,"jlt",'J' }, { 0x1200,0xFF00,"jle",'J' },
    { 0x1300,0xFF00,"jeq",'J' }, { 0x1400,0xFF00,"jhe",'J' }, { 0x1500,0xFF00,"jgt",'J' },
    { 0x1600,0xFF00,"jne",'J' }, { 0x1700,0xFF00,"jnc",'J' }, { 0x1800,0xFF00,"joc",'J' },
    { 0x1900,0xFF00,"jno",'J' }, { 0x1A00,0xFF00,"jl",'J' },  { 0x1B00,0xFF00,"jh",'J' },
    { 0x1C00,0xFF00,"jop",'J' }, { 0x1D00,0xFF00,"sbo",'C' }, { 0x1E00,0xFF00,"sbz",'C' },
    { 0x1F00,0xFF00,"tb",'C' },
    { 0x0800,0xFF00,"sra",'H' }, { 0x0900,0xFF00,"srl",'H' }, { 0x0A00,0xFF00,"sla",'H' },
    { 0x0B00,0xFF00,"src",'H' },
    { 0x0200,0xFFF0,"li",'I' },  { 0x0220,0xFFF0,"ai",'I' },  { 0x0240,0xFFF0,"andi",'I' },
    { 0x0260,0xFFF0,"ori",'I' }, { 0x0280,0xFFF0,"ci",'I' },
    { 0x02A0,0xFFF0,"stwp",'W' },{ 0x02C0,0xFFF0,"stst",'W' },{ 0x0080,0xFFF0,"lst",'W' },
    { 0x0090,0xFFF0,"lwp",'W' },
    { 0x02E0,0xFFFF,"lwpi",'M' },{ 0x0300,0xFFFF,"limi",'M' },
    { 0x0340,0xFFFF,"idle",'N' },{ 0x0360,0xFFFF,"rset",'N' },{ 0x0380,0xFFFF,"rtwp",'N' },
    { 0x03A0,0xFFFF,"ckon",'N' },{ 0x03C0,0xFFFF,"ckof",'N' },{ 0x03E0,0xFFFF,"lrex",'N' },
};

static uint16_t Word(uint16_t a) {
    return (uint16_t)((dbgPeek(a) << 8) | dbgPeek(a + 1));
}

/**
 * @brief      A general operand (T, S fields) into the buffer ; the address moves past any
 *             word it uses.
 */
static void General(int t,int r,uint16_t *address,char *out) {
    switch (t) {
        case 0: sprintf(out,"r%d",r);break;
        case 1: sprintf(out,"*r%d",r);break;
        case 2: {
            uint16_t w = Word(*address);*address += 2;
            if (r == 0) sprintf(out,"@>%04x",w); else sprintf(out,"@>%04x(r%d)",w,r);
            break;
        }
        default: sprintf(out,"*r%d+",r);break;
    }
}

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address  Where it is
 * @param      buffer   The text (48 characters is enough)
 *
 * @return     Its length in bytes
 */
int DBGDisassemble(uint16_t address,char *buffer) {
    uint16_t start = address & 0xFFFE,a = start;
    uint16_t op = Word(a);a += 2;
    const OPCODE *o = NULL;
    for (size_t i = 0;i < sizeof(opcodes) / sizeof(opcodes[0]) && o == NULL;i++)
        if ((op & opcodes[i].mask) == opcodes[i].opcode) o = &opcodes[i];
    if (o == NULL) { sprintf(buffer,"data >%04x",op);return 2; }
    char s[24],d[24];
    int ts = (op >> 4) & 3,rs = op & 15,td = (op >> 10) & 3,rd = (op >> 6) & 15;
    switch (o->format) {
        case 'D':
            General(ts,rs,&a,s);General(td,rd,&a,d);
            sprintf(buffer,"%-5s%s,%s",o->name,s,d);break;
        case 'R':
            General(ts,rs,&a,s);sprintf(buffer,"%-5s%s,r%d",o->name,s,rd);break;
        case 'X': case 'K':
            General(ts,rs,&a,s);sprintf(buffer,"%-5s%s,%d",o->name,s,rd);break;
        case 'S':
            General(ts,rs,&a,s);sprintf(buffer,"%-5s%s",o->name,s);break;
        case 'J':
            sprintf(buffer,"%-5s>%04x",o->name,(uint16_t)(start + 2 + 2 * (int8_t)(op & 0xFF)));break;
        case 'C':
            sprintf(buffer,"%-5s%d",o->name,(int8_t)(op & 0xFF));break;
        case 'H':
            sprintf(buffer,"%-5sr%d,%d",o->name,op & 15,(op >> 4) & 15);break;
        case 'I':
            sprintf(buffer,"%-5sr%d,>%04x",o->name,op & 15,Word(a));a += 2;break;
        case 'W':
            sprintf(buffer,"%-5sr%d",o->name,op & 15);break;
        case 'M':
            sprintf(buffer,"%-5s>%04x",o->name,Word(a));a += 2;break;
        default:
            strcpy(buffer,o->name);break;
    }
    return (uint16_t)(a - start);
}

/**
 * @brief      Where step over (F8) stops : after a BL, BLWP or XOP.
 *
 * @param[in]  address  The instruction
 *
 * @return     The address after it, or -1 if it is not a call.
 */
int32_t DBGStepOverAddress(uint16_t address) {
    uint16_t op = Word(address & 0xFFFE);
    bool call = (op & 0xFFC0) == 0x0680 || (op & 0xFFC0) == 0x0400 || (op & 0xFC00) == 0x2C00;
    if (!call) return -1;
    char buffer[48];
    return (uint16_t)((address & 0xFFFE) + DBGDisassemble(address,buffer));
}
