// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_execute.h
//      Purpose :   Texas Instruments TMS9995 CPU emulation core.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      This is the emulator itself, written from the TMS9995 Data Manual (documents/
//      tms9995.pdf). It is included by ONE C file of the application, after defining how
//      memory and the CRU are reached, so they are compiled inline :
//
//          #define CPU_READ(address)           ...  a byte (address uint16_t, gives uint8_t)
//          #define CPU_WRITE(address,data)     ...  a byte
//          #define CPU_CRU_IN(bit)             ...  a CRU input bit (bit is the 15 bit CRU
//                                                   address : R12 / 2 + displacement), 0 / 1
//          #define CPU_CRU_OUT(bit,value)      ...  a CRU output bit
//          #include "cpu_execute.h"
//
//      Optional :
//
//          CPU_READ_WORD(address)  A word (address even) : defaults to two CPU_READs, the
//          CPU_WRITE_WORD(a,d)     even byte first, as the 9995's 8 bit bus does them.
//          CPU_PEEK(address)       A byte with no side effects (the debugger) : defaults
//                                  to CPU_READ.
//          CPU_EXTERNAL(code)      An external instruction : code 2 IDLE, 3 RSET, 5 CKON,
//                                  6 CKOF, 7 LREX (Table 4).
//          CPU_ACKNOWLEDGE(level)  An interrupt has been taken : level 0 reset, 1-4, 5 NMI,
//                                  6 MID.
//          CPU_TRAP(pc)            Checked before each instruction : if it is true (it has
//                                  done something instead, such as changed the PC), the
//                                  instruction is not run, and it is checked again.
//
//      Cycles are CLKOUT cycles (the crystal / 4), from Table 9 ("opcodes and all operands
//      off chip") and Table 10 (addressing), plus one wait state for each memory byte access
//      if tms9995.autoWait (the automatic first wait state), plus tms9995.waitCycles, which
//      the machine's macros may add to (READY held low).
//
//      The MP9537 (the TI-99/8's 9995) has no on-chip RAM or decrementer (MAME), so there
//      are none here : all memory, the NMI vector at $FFFC included, is the machine's.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "tms9995_module.h"

#ifndef CPU_READ
#error "Define CPU_READ(address) before including cpu_execute.h"
#endif
#ifndef CPU_WRITE
#error "Define CPU_WRITE(address,data) before including cpu_execute.h"
#endif
#ifndef CPU_CRU_IN
#error "Define CPU_CRU_IN(bit) before including cpu_execute.h"
#endif
#ifndef CPU_CRU_OUT
#error "Define CPU_CRU_OUT(bit,value) before including cpu_execute.h"
#endif
#ifndef CPU_READ_WORD
#define CPU_READ_WORD(a)        ((uint16_t)((CPU_READ((uint16_t)(a)) << 8) | CPU_READ((uint16_t)((a)+1))))
#endif
#ifndef CPU_WRITE_WORD
#define CPU_WRITE_WORD(a,d)     { CPU_WRITE((uint16_t)(a),(uint8_t)((d) >> 8));CPU_WRITE((uint16_t)((a)+1),(uint8_t)(d)); }
#endif
#ifndef CPU_PEEK
#define CPU_PEEK(address)       CPU_READ(address)
#endif
#ifndef CPU_EXTERNAL
#define CPU_EXTERNAL(code)      {}
#endif
#ifndef CPU_ACKNOWLEDGE
#define CPU_ACKNOWLEDGE(level)  {}
#endif
#ifndef CPU_TRAP
#define CPU_TRAP(pc)            (false)
#endif

#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"                                                           // CPUExecuteInstructions(), and
#else                                                                               // CPUExecute() calls DBGExecute().
#define CPUExecuteInstructions CPUExecute
#endif

//
//      The flag register and the MID flag, the 9995's own CRU bits.
//
#define CRU_FLAGS       (0x1EE0 >> 1)                                               // FLAG0-FLAGF
#define CRU_MIDFLAG     (0x1FDA >> 1)                                               // The MID flag

#define INT_RESET       (0)                                                         // Levels, for CPU_ACKNOWLEDGE
#define INT_NMI         (5)
#define INT_MID         (6)

static uint32_t _cycles;                                                            // This instruction's cycles (but waits).
static void _Execute(uint16_t op);
static bool _inhibit;                                                               // No interrupt after this instruction.

// *******************************************************************************************
//
//                                      Memory and the CRU
//
// *******************************************************************************************

static inline uint16_t _RW(uint16_t a) {                                            // Word : the odd bit is ignored.
    tms9995.accesses += 2;
    a &= 0xFFFE;
    return CPU_READ_WORD(a);
}

static inline void _WW(uint16_t a,uint16_t d) {
    tms9995.accesses += 2;
    a &= 0xFFFE;
    CPU_WRITE_WORD(a,d);
}

static inline uint8_t _RB(uint16_t a) {                                             // Byte : only that byte.
    tms9995.accesses++;
    return CPU_READ(a);
}

static inline void _WB(uint16_t a,uint8_t d) {
    tms9995.accesses++;
    CPU_WRITE(a,d);
}

static inline uint16_t _Fetch(void) {                                               // A word at the PC, which moves on.
    uint16_t w = _RW(tms9995.pc);
    tms9995.pc += 2;
    return w;
}

#define REG(n)          ((uint16_t)(tms9995.wp + 2 * (n)))                          // Workspace register n's address.

uint16_t CPUReadWord(uint16_t address) {
    return _RW(address);
}

void CPUWriteWord(uint16_t address,uint16_t data) {
    _WW(address,data);
}

/**
 * @brief      A CRU input bit : the 9995's own bits, else the machine's.
 */
static bool _CRUIn(uint16_t bit) {
    bit &= 0x7FFF;
    if ((bit & 0x7FF0) == CRU_FLAGS) {                                              // The flag register : 2-4 are the
        int n = bit & 15;                                                           // interrupt request latches.
        if (n == 2) return tms9995.int1Latch || tms9995.int1;
        if (n == 3) return false;                                                   // (No decrementer.)
        if (n == 4) return tms9995.int4Latch || tms9995.int4;
        return (tms9995.flags >> n) & 1;
    }
    if (bit == CRU_MIDFLAG) return tms9995.midFlag;
    return CPU_CRU_IN(bit) != 0;
}

/**
 * @brief      A CRU output bit.
 */
static void _CRUOut(uint16_t bit,bool value) {
    bit &= 0x7FFF;
    if ((bit & 0x7FF0) == CRU_FLAGS) {
        int n = bit & 15;
        if (n >= 2 && n <= 4) return;                                               // Inputs only.
        if (value) tms9995.flags |= (1 << n); else tms9995.flags &= ~(1 << n);
        return;
    }
    if (bit == CRU_MIDFLAG) { tms9995.midFlag = value;return; }
    CPU_CRU_OUT(bit,value ? 1 : 0);
}

// *******************************************************************************************
//
//                                          Status
//
// *******************************************************************************************

#define ST_CMP      (ST_LGT | ST_AGT | ST_EQ)

static inline void _Zero(uint16_t v) {                                              // L>, A>, EQ : a word against 0.
    uint16_t st = tms9995.st & ~ST_CMP;
    if (v != 0) st |= ST_LGT;
    if ((int16_t)v > 0) st |= ST_AGT;
    if (v == 0) st |= ST_EQ;
    tms9995.st = st;
}

static inline void _Parity(uint8_t b) {                                             // OP : an odd number of 1s.
    b ^= b >> 4;b ^= b >> 2;b ^= b >> 1;
    if (b & 1) tms9995.st |= ST_OP; else tms9995.st &= ~ST_OP;
}

static inline void _ZeroB(uint8_t v) {                                              // A byte against 0, and its parity.
    _Zero((uint16_t)(v << 8));
    _Parity(v);
}

static inline void _Compare(uint16_t a,uint16_t b) {                                // L>, A>, EQ : a against b.
    uint16_t st = tms9995.st & ~ST_CMP;
    if (a > b) st |= ST_LGT;
    if ((int16_t)a > (int16_t)b) st |= ST_AGT;
    if (a == b) st |= ST_EQ;
    tms9995.st = st;
}

static inline uint16_t _Add(uint16_t sa,uint16_t da) {                              // da + sa : C, OV and the compare.
    uint32_t r = (uint32_t)da + sa;
    uint16_t st = tms9995.st & ~(ST_C | ST_OV);
    if (r > 0xFFFF) st |= ST_C;
    if (((sa ^ r) & (da ^ r)) & 0x8000) st |= ST_OV;
    tms9995.st = st;
    _Zero((uint16_t)r);
    return (uint16_t)r;
}

static inline uint16_t _Sub(uint16_t sa,uint16_t da) {                              // da - sa : C (no borrow), OV.
    uint32_t r = (uint32_t)da + (uint16_t)~sa + 1;
    uint16_t st = tms9995.st & ~(ST_C | ST_OV);
    if (r > 0xFFFF) st |= ST_C;
    if (((sa ^ da) & (da ^ r)) & 0x8000) st |= ST_OV;
    tms9995.st = st;
    _Zero((uint16_t)r);
    return (uint16_t)r;
}

// *******************************************************************************************
//
//                                      Addressing
//
// *******************************************************************************************

static const uint8_t _modeCycles[4] = { 0,2,5,2 };                                  // Table 10, all off chip : Rx, *Rx,
                                                                                    // @(Rx) (@ is 2), *Rx+.
/**
 * @brief      An operand's address.
 *
 * @param[in]  t     The T field : 0 Rx, 1 *Rx, 2 @ or @(Rx), 3 *Rx+
 * @param[in]  r     The register
 * @param[in]  byte  A byte operand (*Rx+ adds 1, not 2)
 *
 * @return     The address (a word's is even when used)
 */
static uint16_t _Address(int t,int r,bool byte) {
    switch (t) {
        case 0:
            return REG(r);
        case 1:
            _cycles += 2;
            return _RW(REG(r));
        case 2: {
            uint16_t a = _Fetch();
            if (r != 0) { a += _RW(REG(r));_cycles += 5; } else _cycles += 2;
            return a;
        }
        default: {
            _cycles += 5;
            uint16_t a = _RW(REG(r));
            _WW(REG(r),a + (byte ? 1 : 2));
            return a;
        }
    }
}

// *******************************************************************************************
//
//                                      Context switches
//
// *******************************************************************************************

/**
 * @brief      Change context : the new WP and PC from the vector, the old WP, PC and ST into
 *             the new R13, R14 and R15.
 */
static void _Switch(uint16_t vector) {
    uint16_t wp = _RW(vector),pc = _RW(vector + 2);
    uint16_t oldWP = tms9995.wp;
    tms9995.wp = wp & 0xFFFE;
    _WW(REG(13),oldWP);
    _WW(REG(14),tms9995.pc);
    _WW(REG(15),tms9995.st);
    tms9995.pc = pc & 0xFFFE;
}

/**
 * @brief      Take an interrupt : the context switch, ST7-11 cleared, the new mask.
 *
 * @param[in]  level   The level : 0 reset, 1-4, INT_NMI, INT_MID
 */
static void _Interrupt(int level) {
    static const uint16_t vectors[7] = { 0x0000,0x0004,0x0008,0x000C,0x0010,0xFFFC,0x0008 };
    _Switch(vectors[level]);
    uint16_t mask = tms9995.st & ST_MASK;
    tms9995.st &= ~(0x01F0 | ST_MASK);                                              // ST7-11 (ST10 the overflow enable).

    if (level == INT_MID) mask = 1;
    else if (level == 0 || level == INT_NMI) mask = 0;
    else if (mask != 0) mask = level - 1;
    tms9995.st |= mask;
    if (level == 1) tms9995.int1Latch = false;
    if (level == 4) tms9995.int4Latch = false;
    if (level == INT_NMI) tms9995.nmiTaken = true;
    if (level == INT_MID) tms9995.midFlag = true;
    tms9995.idle = false;
    _inhibit = true;                                                                // Its first instruction runs first.
    CPU_ACKNOWLEDGE(level);
}

/**
 * @brief      The interrupt to take now, if any.
 *
 * @return     Its level, or -1
 */
static int _Pending(void) {
    if (tms9995.nmi && !tms9995.nmiTaken) return INT_NMI;
    int mask = tms9995.st & ST_MASK;
    if (mask >= 1 && (tms9995.int1Latch || tms9995.int1)) return 1;
    if (mask >= 4 && (tms9995.int4Latch || tms9995.int4)) return 4;
    return -1;
}

/**
 * @brief      Reset : the level 0 context switch (old WP, PC, ST in the new R13-15), then
 *             the status, the interrupt latches, FLAG0, FLAG1 and the MID flag cleared.
 */
void CPUReset(void) {
    tms9995.accesses = 0;tms9995.waitCycles = 0;
    _Switch(0x0000);
    tms9995.st = 0;
    tms9995.int1Latch = tms9995.int4Latch = false;
    tms9995.nmiTaken = false;
    tms9995.flags &= ~3;
    tms9995.midFlag = false;
    tms9995.idle = false;
    tms9995.breakHit = false;
    tms9995.totalCycles = 0;tms9995.frameCycles = 0;
    tms9995.accesses = 0;
    CPU_ACKNOWLEDGE(INT_RESET);
}

// *******************************************************************************************
//
//                                          Instructions
//
// *******************************************************************************************

/**
 * @brief      A MID opcode (Section 4.5.15) : the MID interrupt.
 */
static void _MID(void) {
    _cycles += 20;
    _Interrupt(INT_MID);
}

/**
 * @brief      The dual operand instructions, $4000-$FFFF.
 */
static void _DualOperand(uint16_t op) {
    bool byte = (op & 0x1000) != 0;
    uint16_t sa = _Address((op >> 4) & 3,op & 15,byte);
    uint16_t da = _Address((op >> 10) & 3,(op >> 6) & 15,byte);
    int kind = op >> 13;                                                            // 2 SZC, 3 S, 4 C, 5 A, 6 MOV, 7 SOC
    if (byte) {
        uint8_t s = _RB(sa),d = 0,r = 0;
        if (kind != 6) d = _RB(da);
        switch (kind) {
            case 2: r = d & ~s;_ZeroB(r);_cycles += 5;break;                        // SZCB
            case 3: r = (uint8_t)(_Sub(s << 8,d << 8) >> 8);_Parity(r);_cycles += 5;break;  // SB
            case 4: _Compare(s << 8,d << 8);_Parity(s);_cycles += 5;return;         // CB
            case 5: r = (uint8_t)(_Add(s << 8,d << 8) >> 8);_Parity(r);_cycles += 5;break;  // AB
            case 6: r = s;_ZeroB(r);_cycles += 4;break;                             // MOVB
            default: r = d | s;_ZeroB(r);_cycles += 5;break;                        // SOCB
        }
        _WB(da,r);
    } else {
        uint16_t s = _RW(sa),d = 0,r = 0;
        if (kind != 6) d = _RW(da);
        switch (kind) {
            case 2: r = d & ~s;_Zero(r);_cycles += 8;break;                         // SZC
            case 3: r = _Sub(s,d);_cycles += 8;break;                               // S
            case 4: _Compare(s,d);_cycles += 7;return;                              // C
            case 5: r = _Add(s,d);_cycles += 8;break;                               // A
            case 6: r = s;_Zero(r);_cycles += 6;break;                              // MOV
            default: r = d | s;_Zero(r);_cycles += 8;break;                         // SOC
        }
        _WW(da,r);
    }
}

/**
 * @brief      $2000-$3FFF : COC, CZC, XOR, XOP, LDCR, STCR, MPY, DIV. The source in any
 *             mode, the D field a register (a count for LDCR / STCR, a number for XOP).
 */
static void _Format3(uint16_t op) {
    int d = (op >> 6) & 15,kind = (op >> 10) & 7;
    int count = (d == 0) ? 16 : d;
    bool byte = (kind == 4 || kind == 5) && count <= 8;                             // LDCR / STCR of 8 bits or fewer.
    uint16_t sa = _Address((op >> 4) & 3,op & 15,byte);
    switch (kind) {
        case 0: {                                                                   // COC
            uint16_t s = _RW(sa),w = _RW(REG(d));
            if ((s & w) == s) tms9995.st |= ST_EQ; else tms9995.st &= ~ST_EQ;
            _cycles += 7;break;
        }
        case 1: {                                                                   // CZC
            uint16_t s = _RW(sa),w = _RW(REG(d));
            if ((s & w) == 0) tms9995.st |= ST_EQ; else tms9995.st &= ~ST_EQ;
            _cycles += 7;break;
        }
        case 2: {                                                                   // XOR
            uint16_t r = _RW(sa) ^ _RW(REG(d));
            _Zero(r);
            _WW(REG(d),r);
            _cycles += 8;break;
        }
        case 3: {                                                                   // XOP : R11 the source address.
            uint16_t vector = (uint16_t)(0x0040 + 4 * d);
            _Switch(vector);
            _WW(REG(11),sa);
            tms9995.st = (tms9995.st & ~0x01F0) | ST_X;                             // ST6 set, ST7-11 cleared.
            _inhibit = true;
            _cycles += 22;break;
        }
        case 4: {                                                                   // LDCR
            uint16_t base = _RW(REG(12)) >> 1;
            uint16_t v;
            if (byte) { v = _RB(sa);_ZeroB((uint8_t)v); }
            else { v = _RW(sa);_Zero(v); }
            for (int i = 0;i < count;i++) _CRUOut((uint16_t)(base + i),(v >> i) & 1);
            _cycles += (d == 0) ? 44 : 12 + 2 * count;break;
        }
        case 5: {                                                                   // STCR
            uint16_t base = _RW(REG(12)) >> 1;
            uint16_t v = 0;
            for (int i = 0;i < count;i++) if (_CRUIn((uint16_t)(base + i))) v |= (1 << i);
            if (byte) { _ZeroB((uint8_t)v);_WB(sa,(uint8_t)v); }
            else { _Zero(v);_WW(sa,v); }
            _cycles += (d == 0) ? 47 : (count <= 8 ? 23 + count : 31 + count);break;
        }
        case 6: {                                                                   // MPY : unsigned, into Rd and Rd+1.
            uint32_t r = (uint32_t)_RW(sa) * _RW(REG(d));
            _WW(REG(d),(uint16_t)(r >> 16));
            _WW(REG(d) + 2,(uint16_t)r);
            _cycles += 28;break;
        }
        default: {                                                                  // DIV : Rd,Rd+1 / source.
            uint16_t s = _RW(sa),hi = _RW(REG(d));
            if (s <= hi) {                                                          // Would overflow : OV, nothing else.
                tms9995.st |= ST_OV;
                _cycles += 10;break;
            }
            uint32_t dividend = ((uint32_t)hi << 16) | _RW(REG(d) + 2);
            _WW(REG(d),(uint16_t)(dividend / s));
            _WW(REG(d) + 2,(uint16_t)(dividend % s));
            tms9995.st &= ~ST_OV;
            _cycles += 34;break;
        }
    }
}

/**
 * @brief      $0400-$07FF : the single operand instructions.
 */
static void _Single(uint16_t op) {
    int kind = (op >> 6) & 15;
    if (kind >= 14) { _MID();return; }                                              // $0780-$07FF
    uint16_t sa = _Address((op >> 4) & 3,op & 15,false);
    switch (kind) {
        case 0:                                                                     // BLWP
            _Switch(sa);_inhibit = true;_cycles += 17;break;
        case 1:                                                                     // B
            tms9995.pc = sa & 0xFFFE;_cycles += 4;break;
        case 2: {                                                                   // X : the instruction at the source.
            uint16_t inst = _RW(sa);
            _cycles += 4;
            _Execute(inst);
            break;
        }
        case 3: _WW(sa,0);_cycles += 5;break;                                       // CLR
        case 4: _WW(sa,_Sub(_RW(sa),0));_cycles += 6;break;                         // NEG
        case 5: { uint16_t r = ~_RW(sa);_Zero(r);_WW(sa,r);_cycles += 6;break; }   // INV
        case 6: _WW(sa,_Add(1,_RW(sa)));_cycles += 6;break;                         // INC
        case 7: _WW(sa,_Add(2,_RW(sa)));_cycles += 6;break;                         // INCT
        case 8: _WW(sa,_Add(0xFFFF,_RW(sa)));_cycles += 6;break;                    // DEC
        case 9: _WW(sa,_Add(0xFFFE,_RW(sa)));_cycles += 6;break;                    // DECT
        case 10:                                                                    // BL
            _WW(REG(11),tms9995.pc);tms9995.pc = sa & 0xFFFE;_cycles += 7;break;
        case 11: { uint16_t v = _RW(sa);_WW(sa,(uint16_t)((v << 8) | (v >> 8)));_cycles += 16;break; }  // SWPB
        case 12: _WW(sa,0xFFFF);_cycles += 5;break;                                 // SETO
        default: {                                                                  // ABS : compared before.
            uint16_t v = _RW(sa);
            _Zero(v);
            uint16_t st = tms9995.st & ~(ST_C | ST_OV);
            if (v & 0x8000) {
                uint32_t r = (uint32_t)(uint16_t)~v + 1;
                if (r > 0xFFFF) st |= ST_C;
                if (v == 0x8000) st |= ST_OV;
                v = (uint16_t)r;
            }
            tms9995.st = st;
            _WW(sa,v);
            _cycles += 6;break;
        }
    }
}

/**
 * @brief      $0800-$0BFF : SRA, SRL, SLA, SRC.
 */
static void _Shift(uint16_t op) {
    int w = op & 15,count = (op >> 4) & 15;
    if (count == 0) {
        count = _RW(REG(0)) & 15;
        _cycles += (count == 0) ? 27 : 11 + count;
        if (count == 0) count = 16;
    } else _cycles += 8 + count;
    uint16_t v = _RW(REG(w));
    bool carry = false,overflow = false;
    for (int i = 0;i < count;i++) {
        switch ((op >> 8) & 3) {
            case 0: carry = v & 1;v = (uint16_t)((v >> 1) | (v & 0x8000));break;   // SRA
            case 1: carry = v & 1;v >>= 1;break;                                    // SRL
            case 2: {                                                               // SLA : OV if the sign ever changes.
                carry = (v & 0x8000) != 0;
                uint16_t n = (uint16_t)(v << 1);
                if ((n ^ v) & 0x8000) overflow = true;
                v = n;break;
            }
            default: carry = v & 1;v = (uint16_t)((v >> 1) | (carry ? 0x8000 : 0));break;  // SRC
        }
    }
    _Zero(v);
    uint16_t st = tms9995.st & ~(ST_C | ST_OV);
    if (carry) st |= ST_C;
    if (overflow) st |= ST_OV;
    tms9995.st = st;
    _WW(REG(w),v);
}

/**
 * @brief      $1000-$1FFF : the jumps, SBO, SBZ, TB.
 */
static void _Jump(uint16_t op) {
    int kind = (op >> 8) & 15;
    int8_t disp = (int8_t)(op & 0xFF);
    uint16_t st = tms9995.st;
    bool lgt = st & ST_LGT,agt = st & ST_AGT,eq = st & ST_EQ;
    bool take = false;
    switch (kind) {
        case 0x0: take = true;break;                                                // JMP
        case 0x1: take = !agt && !eq;break;                                         // JLT
        case 0x2: take = !lgt || eq;break;                                          // JLE
        case 0x3: take = eq;break;                                                  // JEQ
        case 0x4: take = lgt || eq;break;                                           // JHE
        case 0x5: take = agt;break;                                                 // JGT
        case 0x6: take = !eq;break;                                                 // JNE
        case 0x7: take = !(st & ST_C);break;                                        // JNC
        case 0x8: take = (st & ST_C) != 0;break;                                    // JOC
        case 0x9: take = !(st & ST_OV);break;                                       // JNO
        case 0xA: take = !lgt && !eq;break;                                         // JL
        case 0xB: take = lgt && !eq;break;                                          // JH
        case 0xC: take = (st & ST_OP) != 0;break;                                   // JOP
        default: {                                                                  // SBO, SBZ, TB
            uint16_t bit = (uint16_t)((_RW(REG(12)) >> 1) + disp);
            if (kind == 0xD) { _CRUOut(bit,true);_cycles += 10; }
            else if (kind == 0xE) { _CRUOut(bit,false);_cycles += 10; }
            else {
                if (_CRUIn(bit)) tms9995.st |= ST_EQ; else tms9995.st &= ~ST_EQ;
                _cycles += 10;
            }
            return;
        }
    }
    if (take) tms9995.pc += 2 * disp;
    _cycles += 4;
}

/**
 * @brief      $0200-$03FF : the immediate and internal register instructions, and the
 *             external instructions. MID for the codes Section 4.5.15 lists.
 */
static void _Immediate(uint16_t op) {
    int kind = (op >> 5) & 15,w = op & 15;
    if (kind <= 7) {                                                                // $0200-$02FF : bit 4 must be 0 (bits
        if (kind == 7 ? (op & 0x1F) != 0 : (op & 0x10) != 0) { _MID();return; }    // 0-4 for LWPI).
    } else if ((op & 0x1F) != 0 || kind == 9) { _MID();return; }                    // $0300-$03FF : bits 0-4 0 ; $0320 MID.
    switch (kind) {
        case 0: { uint16_t i = _Fetch();_WW(REG(w),i);_Zero(i);_cycles += 6;break; }  // LI
        case 1: { uint16_t i = _Fetch();_WW(REG(w),_Add(i,_RW(REG(w))));_cycles += 8;break; }  // AI
        case 2: { uint16_t i = _Fetch();uint16_t r = _RW(REG(w)) & i;_Zero(r);_WW(REG(w),r);_cycles += 8;break; }  // ANDI
        case 3: { uint16_t i = _Fetch();uint16_t r = _RW(REG(w)) | i;_Zero(r);_WW(REG(w),r);_cycles += 8;break; }  // ORI
        case 4: { uint16_t i = _Fetch();_Compare(_RW(REG(w)),i);_cycles += 7;break; }  // CI
        case 5: _WW(REG(w),tms9995.wp);_cycles += 5;break;                          // STWP
        case 6: _WW(REG(w),tms9995.st);_cycles += 5;break;                          // STST
        case 7: tms9995.wp = _Fetch() & 0xFFFE;_cycles += 6;break;                  // LWPI
        case 8: tms9995.st = (tms9995.st & ~ST_MASK) | (_Fetch() & ST_MASK);_cycles += 7;break;  // LIMI
        case 10:                                                                    // IDLE
            tms9995.idle = true;CPU_EXTERNAL(2);_cycles += 8;break;
        case 11:                                                                    // RSET : the mask to 0.
            tms9995.st &= ~ST_MASK;CPU_EXTERNAL(3);_cycles += 8;break;
        case 12: {                                                                  // RTWP
            uint16_t st = _RW(REG(15)),pc = _RW(REG(14)),wp = _RW(REG(13));
            tms9995.st = st;tms9995.pc = pc & 0xFFFE;tms9995.wp = wp & 0xFFFE;
            _cycles += 10;break;
        }
        case 13: CPU_EXTERNAL(5);_cycles += 8;break;                                // CKON
        case 14: CPU_EXTERNAL(6);_cycles += 8;break;                                // CKOF
        default: CPU_EXTERNAL(7);_cycles += 8;break;                                // LREX
    }
}

/**
 * @brief      $0000-$01FF : LST, LWP, DIVS, MPYS ; the rest MID.
 */
static void _Low(uint16_t op) {
    if (op >= 0x0080 && op < 0x0090) {                                              // LST
        tms9995.st = _RW(REG(op & 15));_cycles += 7;return;
    }
    if (op >= 0x0090 && op < 0x00A0) {                                              // LWP
        tms9995.wp = _RW(REG(op & 15)) & 0xFFFE;_cycles += 6;return;
    }
    if (op < 0x0180) { _MID();return; }
    uint16_t sa = _Address((op >> 4) & 3,op & 15,false);
    int16_t s = (int16_t)_RW(sa);
    if (op >= 0x01C0) {                                                             // MPYS : R0 x source, into R0, R1.
        int32_t r = (int32_t)(int16_t)_RW(REG(0)) * s;
        _WW(REG(0),(uint16_t)((uint32_t)r >> 16));
        _WW(REG(1),(uint16_t)r);
        uint16_t st = tms9995.st & ~ST_CMP;
        if (r != 0) st |= ST_LGT;
        if (r > 0) st |= ST_AGT;
        if (r == 0) st |= ST_EQ;
        tms9995.st = st;
        _cycles += 30;
    } else {                                                                        // DIVS : R0,R1 / source.
        int64_t dividend = (int32_t)(((uint32_t)_RW(REG(0)) << 16) | _RW(REG(1)));
        int64_t q = (s != 0) ? dividend / s : 0;
        if (s == 0 || q < -32768 || q > 32767) {                                    // Overflow : OV, nothing else.
            tms9995.st |= ST_OV;
            _cycles += 16;
            return;
        }
        _WW(REG(0),(uint16_t)q);
        _WW(REG(1),(uint16_t)(dividend % s));
        _Zero((uint16_t)q);
        tms9995.st &= ~ST_OV;
        _cycles += 39;
    }
}

/**
 * @brief      Run one instruction (its opcode already fetched).
 */
static void _Execute(uint16_t op) {
    if (op >= 0x4000) _DualOperand(op);
    else if (op >= 0x2000) _Format3(op);
    else if (op >= 0x1000) _Jump(op);
    else if (op >= 0x0C00) _MID();
    else if (op >= 0x0800) _Shift(op);
    else if (op >= 0x0400) _Single(op);
    else if (op >= 0x0200) _Immediate(op);
    else _Low(op);
}

/**
 * @brief      Run instructions.
 *
 * @param[in]  cycles  CLKOUT cycles to run (it may run a few more, to finish an instruction)
 *
 * @return     Cycles run. Fewer if a debugger breakpoint was reached.
 */
int KEEPINRAM(CPUExecuteInstructions)(int cycles) {
    TMS9995STATE *s = &tms9995;
    int done = 0;
    while (done < cycles) {
        _cycles = 0;s->accesses = 0;s->waitCycles = 0;
        if (s->idle) {                                                              // IDLE : until an unmasked interrupt.
            int level = _Pending();
            if (level < 0) {                                                        // Nothing yet : the rest of the time
                s->totalCycles += cycles - done;                                    // passes idle.
                done = cycles;break;
            }
            _cycles += 20;
            _Interrupt(level);
        } else {
            if (s->breakEnabled && (s->pc == s->breakA || s->pc == s->breakB)) {    // The debugger's breakpoints.
                s->breakHit = true;
                break;
            }
            if (CPU_TRAP(s->pc)) continue;
            _inhibit = false;
            _Execute(_Fetch());
            if (!_inhibit) {                                                        // Interrupts between instructions,
                int level = _Pending();                                             // not after BLWP, XOP or a context
                if (level >= 0) { _cycles += 20;_Interrupt(level); }               // switch.
            } else if (s->nmi && !s->nmiTaken) { _cycles += 20;_Interrupt(INT_NMI); }
        }
        uint32_t c = _cycles + s->waitCycles + (s->autoWait ? s->accesses : 0);
        done += c;
        s->totalCycles += c;
    }
    return done;
}

#ifdef CPU_DEBUGGER
/**
 * @brief      Read memory for the debugger's display, with no side effects.
 */
uint8_t CPUPeek(uint16_t address) {
    return CPU_PEEK(address);
}

/**
 * @brief      Run the CPU, under the debugger (which passes straight through if it is off).
 */
int CPUExecute(int cycles) {
    return DBGExecute(cycles);
}
#endif
