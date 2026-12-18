// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tms9995.c
//      Purpose :   TMS9995 CPU : the state, and the interrupt lines.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "tms9995_module.h"

TMS9995STATE tms9995 = { .breakA = -1,.breakB = -1,.autoWait = true };

/**
 * @brief      Set the INT1 line. Its latch is set when it is asserted, and cleared when the
 *             level 1 interrupt is taken : while the line stays asserted it is still
 *             requested (a level, as the TI-99/8's 9901 gives).
 *
 * @param[in]  asserted  true to assert it
 */
void CPUSetInt1(bool asserted) {
    if (asserted && !tms9995.int1) tms9995.int1Latch = true;
    tms9995.int1 = asserted;
}

/**
 * @brief      Set the INT4 line : as INT1, for level 4.
 */
void CPUSetInt4(bool asserted) {
    if (asserted && !tms9995.int4) tms9995.int4Latch = true;
    tms9995.int4 = asserted;
}

/**
 * @brief      Set the NMI line. NMI is taken once each time it is asserted.
 */
void CPUSetNMI(bool asserted) {
    if (!asserted) tms9995.nmiTaken = false;
    tms9995.nmi = asserted;
}
