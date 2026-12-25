// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vdp_commands.c
//      Purpose :   V9938 command engine.
//      Date :      6th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

//
//      Commands run at once, when R#46 is written, so CE is only seen set by the commands
//      that move data to or from the CPU (HMMC, LMMC, LMCM), which wait for each byte.
//      Otherwise they follow the chip as openMSX has it (checked against it, see
//      documents/verify/verify-vdp.md) : the clipping, NY/DY/SY afterwards, S#8/S#9.
//      The coordinates are those of the page layout : X 0-255 or 0-511, Y 0-1023. Expansion
//      RAM is not supported : the MXD and MXS bits of R#45 are ignored.
//

#include <string.h>

#include "vdp_module.h"
#include "vdp_module_local.h"

#define CMD_STOP    (0x0)
#define CMD_POINT   (0x4)
#define CMD_PSET    (0x5)
#define CMD_SRCH    (0x6)
#define CMD_LINE    (0x7)
#define CMD_LMMV    (0x8)
#define CMD_LMMM    (0x9)
#define CMD_LMCM    (0xA)
#define CMD_LMMC    (0xB)
#define CMD_HMMV    (0xC)
#define CMD_HMMM    (0xD)
#define CMD_YMMM    (0xE)
#define CMD_HMMC    (0xF)

#define ARG_MAJ     (0x01)
#define ARG_EQ      (0x02)
#define ARG_DIX     (0x04)
#define ARG_DIY     (0x08)

//
//      How pixels are stored in the current mode.
//
typedef struct _PixelFormat {
    int width;                                                                      // Dots across, 256 or 512
    int bitsPerDot;                                                                 // 2, 4 or 8
    int dotsPerByte;                                                                // 4, 2 or 1
    int bytesPerLine;                                                               // 128 or 256
    uint8_t mask;                                                                   // Colour bits of a dot.
    int dotsShift;                                                                  // log2 of dotsPerByte,
    int bitsShift;                                                                  // of bitsPerDot,
    int lineShift;                                                                  // and of bytesPerLine.
} PIXELFORMAT;

static PIXELFORMAT pf;

/**
 * @brief      Work out the pixel format for the current mode. The V9938's commands work
 *             only in G4-G7 (the V9958's R#25 CMD bit, which lets them work in the other
 *             modes, is not there).
 *
 * @return     false if it is not one of those modes : commands do nothing.
 */
static bool _CMDSetFormat(void) {
    switch(VDPGetScreenMode()) {
        case VM_GRAPHIC4: pf = (PIXELFORMAT){ 256,4,2,128,0x0F,1,2,7 };break;
        case VM_GRAPHIC5: pf = (PIXELFORMAT){ 512,2,4,128,0x03,2,1,7 };break;
        case VM_GRAPHIC6: pf = (PIXELFORMAT){ 512,4,2,256,0x0F,1,2,8 };break;
        case VM_GRAPHIC7: pf = (PIXELFORMAT){ 256,8,1,256,0xFF,0,3,8 };break;
        default:          return false;
    }
    return true;
}

/**
 * @brief      Get the VRAM address of the start of a line (Y wraps, as the chip).
 */
static inline uint32_t _CMDRowAddress(int y) {
    return ((uint32_t)(y & 1023) << pf.lineShift) & (VDP_VRAM_SIZE-1);
}

/**
 * @brief      Get the VRAM address of the byte holding a dot (X and Y wrap, as the chip).
 */
static inline uint32_t _CMDAddress(int x,int y) {
    x &= pf.width - 1;                                                              // X wraps within the line.
    return _CMDRowAddress(y) + (x >> pf.dotsShift);
}

/**
 * @brief      The shift of a dot within its byte (the leftmost dot is in the high bits)
 */
static inline int _CMDShift(int x) {
    return (pf.dotsPerByte - 1 - (x & (pf.dotsPerByte - 1))) << pf.bitsShift;
}

/**
 * @brief      Read a dot.
 */
static uint8_t _CMDReadDot(int x,int y) {
    return (vdpVRAM[_CMDAddress(x,y)] >> _CMDShift(x)) & pf.mask;
}

/**
 * @brief      Apply a logical operation to a dot in a byte.
 *
 * @param      p      The byte
 * @param[in]  shift  The dot's shift in it
 * @param[in]  sc     Source colour (SC), already masked
 * @param[in]  logic  Logical operation, the low 4 bits of R#46
 */
static inline void _CMDApplyDot(uint8_t *p,int shift,uint8_t sc,int logic) {
    if ((logic & 8) && sc == 0) return;                                             // T operations : source 0 is transparent.
    uint8_t dc = (*p >> shift) & pf.mask;
    switch(logic & 7) {
        case 0: dc = sc;break;                                                      // IMP
        case 1: dc = sc & dc;break;                                                 // AND
        case 2: dc = sc | dc;break;                                                 // OR
        case 3: dc = sc ^ dc;break;                                                 // XOR
        case 4: dc = ~sc & pf.mask;break;                                           // NOT
        default: return;                                                            // Invalid : no change.
    }
    *p = (*p & ~(pf.mask << shift)) | (dc << shift);
}

/**
 * @brief      Write a dot, applying a logical operation.
 *
 * @param[in]  x,y        Position
 * @param[in]  colour     Source colour (SC)
 * @param[in]  logic      Logical operation, the low 4 bits of R#46
 */
static void _CMDWriteDot(int x,int y,uint8_t colour,int logic) {
    _CMDApplyDot(&vdpVRAM[_CMDAddress(x,y)],_CMDShift(x),colour & pf.mask,logic);
}

/**
 * @brief      Copy bytes as the chip does, one at a time in the direction of X, so a copy
 *             onto itself that overlaps ahead of the source repeats the bytes. Otherwise
 *             this is the same as memmove().
 *
 * @param      dst    The lowest byte written
 * @param      src    The lowest byte read
 * @param[in]  count  Bytes
 * @param[in]  step   1 (left to right) or -1
 */
static void _CMDCopyBytes(uint8_t *dst,const uint8_t *src,int count,int step) {
    if (step > 0 && dst > src && dst < src + count) {                               // Each byte read after the one
        for (int i = 0;i < count;i++) dst[i] = src[i];                              // before it is written.
    } else if (step < 0 && dst < src && src < dst + count) {
        for (int i = count-1;i >= 0;i--) dst[i] = src[i];
    } else {
        memmove(dst,src,count);
    }
}

/**
 * @brief      The lowest X of a row of dots (or bytes) from a start, a count and a step.
 *             The start wraps, as the chip : a row of more than one is never off the edge
 *             (_CMDClipX).
 */
static inline int _CMDRowLow(int x,int count,int step,int width) {
    x &= width - 1;
    return (step > 0) ? x : x - (count - 1);
}

/**
 * @brief      Apply a logical operation to whole bytes : n bytes from p, each with the
 *             colour in every dot (all). T operations are handled by the caller.
 */
static void _CMDOpBytes(uint8_t *p,int n,uint8_t all,int op) {
    switch(op) {
        case 0:  memset(p,all,n);break;                                             // IMP
        case 1:  for (int i = 0;i < n;i++) p[i] &= all;break;                       // AND
        case 2:  for (int i = 0;i < n;i++) p[i] |= all;break;                       // OR
        case 3:  for (int i = 0;i < n;i++) p[i] ^= all;break;                       // XOR
        default: memset(p,(uint8_t)~all,n);break;                                   // NOT
    }
}

/**
 * @brief      Apply a logical operation to the dots of a byte selected by a mask.
 */
static inline void _CMDOpMasked(uint8_t *p,uint8_t mask,uint8_t all,int op) {
    uint8_t v = *p,r;
    switch(op) {
        case 0:  r = all;break;
        case 1:  r = v & all;break;
        case 2:  r = v | all;break;
        case 3:  r = v ^ all;break;
        default: r = ~all;break;
    }
    *p = (v & ~mask) | (r & mask);
}

/**
 * @brief      The mask of dots d0 to d1 (0 is the leftmost) of a byte.
 */
static inline uint8_t _CMDDotMask(int d0,int d1) {
    int dpm = pf.dotsPerByte - 1;
    return ((1u << ((d1 - d0 + 1) << pf.bitsShift)) - 1) << ((dpm - d1) << pf.bitsShift);
}

/**
 * @brief      LMMV on a row : a logical operation with one colour on dots lo to lo+count-1.
 *             The order doesn't matter, so it is done a byte at a time, with the colour
 *             repeated across the byte.
 */
static void _CMDFillRow(uint32_t row,int lo,int count,uint8_t colour,int logic) {
    uint8_t sc = colour & pf.mask;
    if ((logic & 8) && sc == 0) return;                                             // T : nothing is drawn.
    int op = logic & 7;
    if (op > 4) return;                                                             // Invalid : no change.
    uint8_t all = sc * (0xFF / pf.mask);                                            // The colour in every dot of a byte.
    int dpm = pf.dotsPerByte - 1,hi = lo + count - 1;
    int first = lo >> pf.dotsShift,last = hi >> pf.dotsShift;
    uint8_t *p = vdpVRAM + row;
    if (first == last) {                                                            // All in one byte.
        _CMDOpMasked(p + first,_CMDDotMask(lo & dpm,hi & dpm),all,op);
        return;
    }
    _CMDOpMasked(p + first,_CMDDotMask(lo & dpm,dpm),all,op);                       // Part of a byte at each end,
    _CMDOpMasked(p + last,_CMDDotMask(0,hi & dpm),all,op);
    _CMDOpBytes(p + first + 1,last - first - 1,all,op);                             // whole bytes between.
}

/**
 * @brief      LMMM on a row where source and destination dots are in the same place in
 *             their bytes, with IMP : whole bytes copied, the ends masked. The bytes are
 *             done in the direction of X, so overlaps repeat as they would a dot at a time.
 *
 * @param      dst,src  The lowest byte of each
 * @param[in]  lo,hi    The dot in the byte of the lowest and the highest dots
 * @param[in]  n        Bytes
 * @param[in]  step     1 (left to right) or -1
 */
static void _CMDCopyAlignedRow(uint8_t *dst,const uint8_t *src,int lo,int hi,int n,int step) {
    int dpm = pf.dotsPerByte - 1;
    if (n == 1) {
        uint8_t m = _CMDDotMask(lo,hi);
        *dst = (*dst & ~m) | (*src & m);
        return;
    }
    uint8_t m1 = _CMDDotMask(lo,dpm),m2 = _CMDDotMask(0,hi);
    if (step > 0) {
        *dst = (*dst & ~m1) | (*src & m1);
        _CMDCopyBytes(dst + 1,src + 1,n - 2,step);
        dst[n-1] = (dst[n-1] & ~m2) | (src[n-1] & m2);
    } else {
        dst[n-1] = (dst[n-1] & ~m2) | (src[n-1] & m2);
        _CMDCopyBytes(dst + 1,src + 1,n - 2,step);
        *dst = (*dst & ~m1) | (*src & m1);
    }
}

//
//      The dot at a time LMMM loop, for one logical operation. Everything is in locals :
//      the writes through a byte pointer would otherwise reload pf and vdpVRAM each dot.
//
#define COPYDOTS(transparent,expr)                                                  \
    for (int n = 0;n < count;n++) {                                                 \
        uint8_t sc = (s[sx >> dsh] >> ((dpm - (sx & dpm)) << bsh)) & mask;          \
        if (!(transparent) || sc != 0) {                                            \
            uint8_t *p = d + (dx >> dsh);                                           \
            int shift = (dpm - (dx & dpm)) << bsh;                                  \
            uint8_t dc = (*p >> shift) & mask;                                      \
            dc = (expr);                                                            \
            *p = (*p & ~(mask << shift)) | (dc << shift);                           \
        }                                                                           \
        sx += step;dx += step;                                                      \
    }

/**
 * @brief      LMMM on a row : count dots from (sx,srow) to (dx,drow), one at a time in the
 *             direction of X (they may overlap), with a logical operation. With IMP it is
 *             a byte copy when the dots are in the same place in their bytes (always in G7).
 */
static void _CMDCopyDotsRow(uint32_t srow,int sx,uint32_t drow,int dx,int count,int step,int logic) {
    int dpm = pf.dotsPerByte - 1;
    if (logic == 0) {
        int slo = _CMDRowLow(sx,count,step,pf.width),dlo = _CMDRowLow(dx,count,step,pf.width);
        if (((slo ^ dlo) & dpm) == 0) {
            int dhi = dlo + count - 1;
            _CMDCopyAlignedRow(vdpVRAM + drow + (dlo >> pf.dotsShift),vdpVRAM + srow + (slo >> pf.dotsShift),
                               dlo & dpm,dhi & dpm,(dhi >> pf.dotsShift) - (dlo >> pf.dotsShift) + 1,step);
            return;
        }
    }
    if ((logic & 7) > 4) return;                                                    // Invalid : no change.
    const uint8_t *s = vdpVRAM + srow;
    uint8_t *d = vdpVRAM + drow;
    int dsh = pf.dotsShift,bsh = pf.bitsShift;
    uint8_t mask = pf.mask;
    sx &= pf.width - 1;dx &= pf.width - 1;
    switch(logic) {
        case 0x0: COPYDOTS(0,sc);break;
        case 0x1: COPYDOTS(0,sc & dc);break;
        case 0x2: COPYDOTS(0,sc | dc);break;
        case 0x3: COPYDOTS(0,sc ^ dc);break;
        case 0x4: COPYDOTS(0,~sc & mask);break;
        case 0x8: COPYDOTS(1,sc);break;
        case 0x9: COPYDOTS(1,sc & dc);break;
        case 0xA: COPYDOTS(1,sc | dc);break;
        case 0xB: COPYDOTS(1,sc ^ dc);break;
        default:  COPYDOTS(1,~sc & mask);break;
    }
}

#undef COPYDOTS

//
//      Register access helpers.
//
static inline int _SX(void) { return vdp.reg[32] | ((vdp.reg[33] & 1) << 8); }
static inline int _SY(void) { return vdp.reg[34] | ((vdp.reg[35] & 3) << 8); }
static inline int _DX(void) { return vdp.reg[36] | ((vdp.reg[37] & 1) << 8); }
static inline int _DY(void) { return vdp.reg[38] | ((vdp.reg[39] & 3) << 8); }
static inline int _NX(void) { return vdp.reg[40] | ((vdp.reg[41] & 1) << 8); }
static inline int _NY(void) { return vdp.reg[42] | ((vdp.reg[43] & 3) << 8); }
static inline void _SetSY(int y) { y &= 1023;vdp.reg[34] = y & 0xFF;vdp.reg[35] = y >> 8; }
static inline void _SetDY(int y) { y &= 1023;vdp.reg[38] = y & 0xFF;vdp.reg[39] = y >> 8; }
static inline void _SetNY(int n) { n &= 1023;vdp.reg[42] = n & 0xFF;vdp.reg[43] = n >> 8; }

/**
 * @brief      Mark the command finished : CE off, command code cleared from R#46.
 */
static void _CMDEnd(void) {
    vdp.commandRunning = false;
    vdp.cmd.command = 0;
    vdp.reg[46] &= 0x0F;
}

/**
 * @brief      S#8/S#9 read the chip's source X counter, which every command reading a
 *             source leaves behind (as openMSX : the data book only documents SRCH).
 */
static void _CMDSetSourceX(int x) {
    vdp.status[8] = x & 0xFF;vdp.status[9] = (x >> 8) & 1;
}

/**
 * @brief      COL : R#44 and S#7 are the same register.
 */
static void _CMDSetColour(uint8_t c) {
    vdp.reg[44] = vdp.status[7] = c;
}

/**
 * @brief      Dots (or bytes) in a row, clipped at the left or right edge as the chip.
 *             A start off the right of the screen does one, wrapped.
 *
 * @param[in]  sx,dx   Start X (in units), sx < 0 if there is no source
 * @param[in]  nx      NX (in units)
 * @param[in]  width   Width (in units)
 */
static int _CMDClipX(int sx,int dx,int nx,int width) {
    if (dx >= width || sx >= width) return 1;
    if (nx == 0) nx = width;
    if (vdp.reg[45] & ARG_DIX) {
        int edge = (sx >= 0 && sx < dx) ? sx : dx;
        return nx < edge + 1 ? nx : edge + 1;
    }
    int edge = sx > dx ? sx : dx;
    return nx < width - edge ? nx : width - edge;
}

/**
 * @brief      Rows to do : NY (0 is 1024), stopping at line 0 going up. Going down they
 *             wrap from line 1023 to 0.
 */
static int _CMDClipY(int sy,int dy) {
    int ny = _NY();if (ny == 0) ny = 1024;
    if (vdp.reg[45] & ARG_DIY) {
        int edge = (sy >= 0 && sy < dy) ? sy : dy;
        if (ny > edge + 1) ny = edge + 1;
    }
    return ny;
}

/**
 * @brief      Rectangle commands, NY rows of NX dots (or bytes), clipped as _CMDClipX and
 *             _CMDClipY. Afterwards DY (and SY) are past the last row, NY counted down.
 *
 * @param[in]  cmd    Command
 * @param[in]  logic  Logical operation
 */
static void _CMDRectangle(int cmd,int logic) {
    uint8_t arg = vdp.reg[45];
    int stepX = (arg & ARG_DIX) ? -1 : 1,stepY = (arg & ARG_DIY) ? -1 : 1;
    bool hasSource = (cmd == CMD_LMMM || cmd == CMD_HMMM || cmd == CMD_YMMM);
    bool byteMode = (cmd >= CMD_HMMV);                                              // High speed commands work in bytes.
    int unit = byteMode ? pf.dotsPerByte : 1;                                       // Dots in one step.
    int width = pf.width / unit;                                                    // Steps across the screen.
    int sx = _SX() / unit,dx = _DX() / unit;
    int nx;
    if (cmd == CMD_YMMM) {                                                          // YMMM : DX to the edge, from SY to DY.
        sx = dx;
        nx = _CMDClipX(-1,dx,512 / unit,width);
    } else {
        nx = _CMDClipX(hasSource ? sx : -1,dx,_NX() / unit,width);
    }
    int sy = _SY(),dy = _DY();
    int ny = _CMDClipY(hasSource ? sy : -1,dy);
    uint8_t colour = vdp.reg[44];
    for (int row = 0;row < ny;row++) {                                              // A row at a time (rows may overlap).
        uint32_t drow = _CMDRowAddress(dy);
        switch(cmd) {
            case CMD_LMMV:
                _CMDFillRow(drow,_CMDRowLow(dx,nx,stepX,width),nx,colour,logic);
                break;
            case CMD_LMMM:
                _CMDCopyDotsRow(_CMDRowAddress(sy),sx,drow,dx,nx,stepX,logic);
                break;
            case CMD_HMMV:
                memset(vdpVRAM + drow + _CMDRowLow(dx,nx,stepX,width),colour,nx);
                break;
            case CMD_HMMM:
            case CMD_YMMM:
                _CMDCopyBytes(vdpVRAM + drow + _CMDRowLow(dx,nx,stepX,width),
                              vdpVRAM + _CMDRowAddress(sy) + _CMDRowLow(sx,nx,stepX,width),nx,stepX);
                break;
        }
        sy += stepY;dy += stepY;
    }
    _SetNY(_NY() - ny);
    _SetDY(dy);
    if (hasSource) _SetSY(sy);
    if (cmd == CMD_LMMM || cmd == CMD_HMMM) _CMDSetSourceX(_SX());                  // The counter is back at SX.
}

/**
 * @brief      LINE : NX is the long side, NY the short side, MAJ says which axis is long.
 *             As the chip : the error term is the source X counter, NX+1 dots are drawn,
 *             it stops at the left or right edge or going above line 0.
 */
static void _CMDLine(int logic) {
    uint8_t arg = vdp.reg[45];
    int stepX = (arg & ARG_DIX) ? -1 : 1,stepY = (arg & ARG_DIY) ? -1 : 1;
    unsigned major = _NX(),minor = _NY();
    unsigned error = (major - 1) >> 1;                                              // Unsigned, as the chip.
    unsigned count = 0;
    int x = _DX(),y = _DY();
    uint8_t colour = vdp.reg[44];
    while (1) {
        _CMDWriteDot(x,y,colour,logic);
        if ((arg & ARG_MAJ) == 0) {                                                 // X is the long side.
            x += stepX;
            if (count++ == major || (x & pf.width)) break;
            if (error < minor) {
                error += major;
                y += stepY;
                if (y < 0) break;
            }
        } else {                                                                    // Y is the long side.
            y += stepY;
            if (y < 0) break;
            if (error < minor) {
                error += major;
                x += stepX;
            }
        }
        error = (error - minor) & 1023;
        if ((arg & ARG_MAJ) && (count++ == major || (x & pf.width))) break;
    }
    _SetDY(y);
    _CMDSetSourceX(error);
}

/**
 * @brief      SRCH : look along a line from SX,SY for the colour in R#44. As on the real
 *             chip, with EQ clear it stops at a dot of that colour, with EQ set at a dot
 *             of any other colour. BD is set if it was found (and not cleared if not :
 *             reading S#9 clears it), S#8/S#9 say where it stopped.
 */
static void _CMDSearch(void) {
    uint8_t arg = vdp.reg[45];
    int stepX = (arg & ARG_DIX) ? -1 : 1;
    int x = _SX(),y = _SY();
    uint8_t colour = vdp.reg[44] & pf.mask;
    bool equalStop = (arg & ARG_EQ) == 0;
    while (1) {
        if ((_CMDReadDot(x,y) == colour) == equalStop) {
            vdp.borderDetected = true;
            break;
        }
        x += stepX;
        if (x & pf.width) break;                                                    // Off either edge.
    }
    _CMDSetSourceX(x);
}

/**
 * @brief      Move on to the next dot or byte of a CPU transfer.
 *
 * @return     false when the transfer is complete.
 */
static bool _CMDTransferNext(void) {
    VDPCOMMAND *c = &vdp.cmd;
    c->x += c->stepX;
    if (--c->countX > 0) return true;                                               // More in this row.
    c->x = c->startX;                                                               // Next row.
    c->countX = c->rowCount;
    c->y += c->stepY;
    _SetNY(_NY() - 1);
    if (c->command == CMD_LMCM) _SetSY(c->y); else _SetDY(c->y);
    return --c->countY != 0;
}

/**
 * @brief      Do one step of a CPU transfer with the byte in R#44 (HMMC, LMMC).
 */
static void _CMDTransferWrite(uint8_t value) {
    VDPCOMMAND *c = &vdp.cmd;
    vdp.cmd.pending = false;
    if (c->command == CMD_HMMC) {
        vdpVRAM[_CMDAddress(c->x * pf.dotsPerByte,c->y)] = value;
    } else {
        _CMDWriteDot(c->x,c->y,value,c->logic);
    }
    if (!_CMDTransferNext()) _CMDEnd();
}

/**
 * @brief      Set up a CPU transfer.
 */
static void _CMDTransferStart(int cmd,int logic) {
    VDPCOMMAND *c = &vdp.cmd;
    uint8_t arg = vdp.reg[45];
    int unit = (cmd == CMD_HMMC) ? pf.dotsPerByte : 1;
    c->command = cmd;c->logic = logic;
    c->stepX = (arg & ARG_DIX) ? -1 : 1;c->stepY = (arg & ARG_DIY) ? -1 : 1;
    c->width = pf.width / unit;
    if (cmd == CMD_LMCM) {
        c->startX = c->x = _SX();c->y = _SY();
    } else {
        c->startX = c->x = _DX() / unit;c->y = _DY();
    }
    c->rowCount = c->countX = _CMDClipX(-1,c->startX,_NX() / unit,c->width);
    c->countY = _CMDClipY(-1,c->y);
    vdp.commandRunning = true;
    if (cmd == CMD_LMCM) {                                                          // First dot is ready to read.
        _CMDSetColour(_CMDReadDot(c->x,c->y));
        _CMDSetSourceX(c->x);
    } else if (vdp.cmd.pending) {                                                   // R#44 written since the last transfer :
        _CMDTransferWrite(vdp.reg[44]);                                             // it is the first byte.
    }
}

/**
 * @brief      R#44 written : COL (also S#7), the next byte of HMMC or LMMC.
 */
void VDPCommandColourWritten(uint8_t value) {
    vdp.status[7] = value;
    vdp.cmd.pending = true;
    if (vdp.commandRunning && (vdp.cmd.command == CMD_HMMC || vdp.cmd.command == CMD_LMMC)) {
        if (!_CMDSetFormat()) { _CMDEnd();return; }                                 // (The mode changed.)
        _CMDTransferWrite(value);
    }
}

/**
 * @brief      S#7 read : LMCM moves on to the next dot.
 */
void VDPCommandStatus7Read(void) {
    vdp.cmd.pending = true;
    if (vdp.commandRunning && vdp.cmd.command == CMD_LMCM) {
        if (!_CMDSetFormat()) { _CMDEnd();return; }
        if (_CMDTransferNext()) {
            _CMDSetColour(_CMDReadDot(vdp.cmd.x,vdp.cmd.y));
            _CMDSetSourceX(vdp.cmd.x);
        } else {
            _CMDEnd();
        }
    }
}

/**
 * @brief      R#46 written : start a command.
 *
 * @param[in]  value  Command (high 4 bits) and logical operation (low 4 bits)
 */
void VDPCommandStart(uint8_t value) {
    int cmd = value >> 4,logic = value & 0x0F;
    vdp.commandRunning = false;                                                     // Any command in progress is stopped.
    vdp.cmd.command = 0;
    if (!_CMDSetFormat()) { _CMDEnd();return; }                                     // Not G4-G7 : nothing happens.
    switch(cmd) {
        case CMD_STOP:
            break;
        case CMD_POINT:
            _CMDSetColour(_CMDReadDot(_SX(),_SY()));
            break;
        case CMD_PSET:
            _CMDWriteDot(_DX(),_DY(),vdp.reg[44],logic);
            break;
        case CMD_SRCH:
            _CMDSearch();
            break;
        case CMD_LINE:
            _CMDLine(logic);
            break;
        case CMD_LMMV:case CMD_LMMM:case CMD_HMMV:case CMD_HMMM:case CMD_YMMM:
            _CMDRectangle(cmd,logic);
            break;
        case CMD_LMCM:case CMD_LMMC:case CMD_HMMC:
            _CMDTransferStart(cmd,logic);
            if (vdp.commandRunning) return;                                         // Still running.
            break;
    }
    _CMDEnd();
}
