// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_9901.c
//      Purpose :   The TMS9901 (CRU bits 0-31) : its interrupts, its timer, its I/O ports,
//                  and the keyboard and joysticks it scans.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Bit 0 chooses the interrupt mode (0) or the clock mode (1). In interrupt mode bits
//      1-15 written are the interrupt masks and read are the INT pins (0 : active). In
//      clock mode bits 1-14 written load the timer, read give the value latched on going
//      into clock mode ; bit 15 read is INTREQ, written 0 resets the chip. Bits 16-31 are
//      P0-P15 : a write makes the pin an output.
//
//      The pins on the 99/8 (from ROM0's keyboard scan, INTSIM, and MAME) :
//
//          INT1    the PEB, and the mapper's violations            (MEMViolation())
//          INT2    the VDP
//          INT3    the timer
//          INT6    joystick fire
//          INT7-10 the keyboard's rows (the joystick's up, left, right, down)
//          P0-P3   the keyboard column 0-13 ; 14, 15 the joysticks
//          P4      CRUS (ti8_memory.c)           P5  PTGEN* (ti8_memory.c)
//
//      The keyboard is read once a frame into a matrix : column 0 is SHIFT (bit 7), CTRL
//      (8), FCTN (9), ALPHA LOCK (10) ; columns 1-13 four keys each, from ROM0's table
//      (Rkeytb, at bit 10, 9, 8, 7). The PC's keys go to the key in the same place ; the
//      arrows, backspace and escape to FCTN and a key, as on the 4A.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "ti8_local.h"
#include "keyboard_module.h"
#include "hid_module.h"
#include "usb_keycodes.h"

T9901STATE t9901;

static uint16_t matrix[16];                                                         // Keys down : bits 6-10, per column.
static uint16_t forced[16];                                                         // Keys held down by T9901ForceKeys().

#define TIMER_PRESCALE  (64)                                                        // The decrementer : CLKOUT / 64.

/**
 * @brief      The CPU's INT1 : any interrupt that is active and enabled.
 */
static void _Update(void) {
    uint16_t active = t9901.inputs;
    if (t9901.timerInterrupt) active |= (1 << 3);
    bool req = (active & t9901.mask & 0xFFFE) != 0;
    t9901.intreq = req;
    CPUSetInt1(req);
}

/**
 * @brief      Reset (power on, or bit 15 written 0 in clock mode) : interrupt mode, all
 *             masked, the timer stopped, the ports inputs.
 */
void T9901Reset(void) {
    uint16_t inputs = t9901.inputs;
    memset(&t9901,0,sizeof(t9901));
    t9901.inputs = inputs;
    _Update();
}

/**
 * @brief      An interrupt pin, 1-15 (true : active).
 */
void T9901SetInput(int n,bool active) {
    uint16_t bit = (uint16_t)(1 << n);
    uint16_t now = active ? (t9901.inputs | bit) : (t9901.inputs & ~bit);
    if (now != t9901.inputs) { t9901.inputs = now;_Update(); }
}

/**
 * @brief      Run the timer for a number of CLKOUT cycles.
 */
void T9901Clock(int cycles) {
    if (t9901.clockRegister == 0) return;
    t9901.prescale += cycles;
    while (t9901.prescale >= TIMER_PRESCALE) {
        t9901.prescale -= TIMER_PRESCALE;
        if (--t9901.decrementer <= 0) {                                             // Reaches 0 : interrupt, and reload.
            t9901.decrementer = t9901.clockRegister;
            if (!t9901.timerInterrupt) { t9901.timerInterrupt = true;_Update(); }
        }
    }
}

/**
 * @brief      A CRU bit written, 0-31.
 */
void T9901Write(int bit,bool value) {
    if (bit == 0) {
        if (value && !t9901.clockMode) t9901.readRegister = (uint16_t)t9901.decrementer;
        t9901.clockMode = value;
        return;
    }
    if (bit < 16) {
        if (t9901.clockMode) {
            if (bit == 15) { if (!value) T9901Reset();return; }
            uint16_t b = (uint16_t)(1 << (bit - 1));
            t9901.clockRegister = value ? (t9901.clockRegister | b) : (t9901.clockRegister & ~b);
            t9901.decrementer = t9901.clockRegister;                                // Loading it restarts the count.
            t9901.prescale = 0;
        } else {
            uint16_t b = (uint16_t)(1 << bit);
            t9901.mask = value ? (t9901.mask | b) : (t9901.mask & ~b);
            if (bit == 3) t9901.timerInterrupt = false;                             // Writing mask 3 clears the timer's.
            _Update();
        }
        return;
    }
    int p = bit - 16;                                                               // P0-P15 : outputs.
    uint16_t b = (uint16_t)(1 << p);
    t9901.outputs = value ? (t9901.outputs | b) : (t9901.outputs & ~b);
    t9901.isOutput |= b;
    if (p == 4 || p == 5) MEMCRUWrite((uint16_t)bit,value);                         // CRUS, PTGEN*.
}

/**
 * @brief      The column the keyboard is scanning : P0-P3.
 */
static int _Column(void) {
    return t9901.outputs & 15;
}

/**
 * @brief      A CRU bit read, 0-31.
 */
bool T9901Read(int bit) {
    if (bit == 0) return t9901.clockMode;
    if (bit < 16) {
        if (t9901.clockMode) {
            if (bit == 15) return t9901.intreq;
            return (t9901.readRegister >> (bit - 1)) & 1;
        }
        if (bit == 3 && t9901.timerInterrupt) return false;
        if (bit >= 6 && bit <= 10 && (matrix[_Column()] & (1 << bit))) return false;// A key down : 0.
        return (t9901.inputs & (1 << bit)) == 0;                                     // The pins : 0 is active.
    }
    int p = bit - 16;
    if (t9901.isOutput & (1 << p)) return (t9901.outputs >> p) & 1;
    return true;
}

//
//      The keys in each column, at bits 10, 9, 8, 7 (ROM0's Rkeytb) : 0 none. Characters
//      are those of the PC key in the same place (KBDIsKeyDown's names).
//
static const uint8_t keyTable[14][4] = {
    { 0 },                                                                          // 0 : the modifiers (below)
    { '1','q','a','z' },{ '2','w','s','x' },{ '3','e','d','c' },{ '4','r','f','v' },
    { '5','t','g','b' },{ '6','y','h','n' },{ '7','u','j','m' },{ '8','i','k',',' },
    { '9','o','l','.' },{ '0','p',';','/' },{ '=','[','\'',0 },{ '-',']',KBD_RETURN,' ' },
    { '\\','`',0,0 }
};

//
//      The PC keys with no key of their own : FCTN and a key (column, bit).
//
typedef struct { uint8_t usb;uint8_t column,bit; } FCTNKEY;

static const FCTNKEY fctnKeys[] = {
    { KEY_UP,3,9 },{ KEY_LEFT,2,8 },{ KEY_RIGHT,3,8 },{ KEY_DOWN,2,7 },             // E S D X
    { KEY_BACKSPACE,2,8 },                                                          // S : left
    { KEY_ESC,9,10 },                                                               // 9 : BACK
    { KEY_DELETE,1,10 },                                                            // 1 : DELETE
    { KEY_INSERT,2,10 },                                                            // 2 : INSERT
};

static bool waiting = false;                                                        // For the menu's keys to be let go

void TI8WaitControls(void) { waiting = true; }

static bool _AnyKeyDown(void) {
    for (int i = 4;i < 0xE8;i++) if (KBDIsUSBKeyDown(i)) return true;
    return false;
}

/**
 * @brief      Read the keyboard and gamepads into the matrix (once a frame).
 */
void T9901ScanKeyboard(void) {
    uint16_t m[16];
    memset(m,0,sizeof(m));
    if (waiting && _AnyKeyDown()) { memcpy(matrix,forced,sizeof(matrix));return; }
    waiting = false;
    for (int c = 1;c < 14;c++) {
        for (int k = 0;k < 4;k++) {
            uint8_t ch = keyTable[c][k];
            if (ch != 0 && KBDIsKeyDown(ch)) m[c] |= (uint16_t)(1 << (10 - k));
        }
    }
    bool fctn = KBDIsUSBKeyDown(KEY_LEFTALT) || KBDIsUSBKeyDown(KEY_RIGHTALT);
    for (unsigned i = 0;i < sizeof(fctnKeys) / sizeof(fctnKeys[0]);i++) {
        if (KBDIsUSBKeyDown(fctnKeys[i].usb)) {
            m[fctnKeys[i].column] |= (uint16_t)(1 << fctnKeys[i].bit);fctn = true;
        }
    }
    if (KBDIsUSBKeyDown(KEY_LEFTSHIFT)) m[0] |= 1 << 7;                             // Column 0 : SHIFT, CTRL, FCTN, ALPHA.
    if (KBDIsUSBKeyDown(KEY_RIGHTSHIFT)) m[11] |= 1 << 7;                           // The second SHIFT.
    if (KBDIsUSBKeyDown(KEY_LEFTCTRL) || KBDIsUSBKeyDown(KEY_RIGHTCTRL)) m[0] |= 1 << 8;
    if (fctn) m[0] |= 1 << 9;
    if (KBDIsUSBKeyDown(KEY_CAPSLOCK)) m[0] |= 1 << 10;
    for (int j = 0;j < 2;j++) {                                                     // Joysticks 1, 2 : columns 14, 15.
        const HIDGAMEPAD *pad = HIDReadGamepad((uint32_t)j);
        if (pad == NULL || !pad->connected) continue;
        if (pad->a || pad->b || pad->x || pad->y) m[14 + j] |= 1 << 6;
        if (pad->dy < 0) m[14 + j] |= 1 << 7;
        if (pad->dx < 0) m[14 + j] |= 1 << 8;
        if (pad->dx > 0) m[14 + j] |= 1 << 9;
        if (pad->dy > 0) m[14 + j] |= 1 << 10;
    }
    //
    //      The ROM reads SHIFT, CTRL and FCTN first, and then the other keys. If one of each goes down at once (as the arrows
    //      do) it could see only the key. So a key that comes with a change to those waits until the next frame.
    //
    static uint16_t last[16];
    const uint16_t shift2 = 1 << 7;                                                 // In column 11
    const bool isChange = m[0] != last[0] || ((m[11] ^ last[11]) & shift2) != 0;
    for (int c = 1;c < 14 && isChange;c++) m[c] &= last[c] | ((c == 11) ? shift2 : 0);
    memcpy(last,m,sizeof(last));
    for (int c = 0;c < 16;c++) matrix[c] = m[c] | forced[c];
}

/**
 * @brief      Hold keys down whatever the keyboard does (typing from the command line) :
 *             a column's bits, 0 to let them go.
 */
void T9901ForceKeys(int column,uint16_t bits) {
    forced[column & 15] = bits;
    matrix[column & 15] |= bits;
}

/**
 * @brief      The column and bit of a character's key, and whether it needs SHIFT : false
 *             if there is no such key. (Letters are the unshifted keys : ALPHA LOCK is on.)
 */
bool T9901FindKey(char ch,int *column,int *bit,bool *shift) {
    static const char from[] = "!@#$%^&*()+{\"_}<>:?|~",to[] = "1234567890=['-],.;/\\`";
    *shift = false;
    if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
    if (ch == '\n') ch = KBD_RETURN;
    const char *f = (ch != 0) ? strchr(from,ch) : NULL;
    if (f != NULL) { ch = to[f - from];*shift = true; }
    for (int c = 1;c < 14;c++)
        for (int k = 0;k < 4;k++)
            if (keyTable[c][k] != 0 && keyTable[c][k] == (uint8_t)ch) { *column = c;*bit = 10 - k;return true; }
    return false;
}
