// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      display.c
//      Purpose :   V9958 display : draws each line of the picture from VRAM.
//      Date :      6th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

//
//      A frame is 240 lines (each shown three times on the 720 line HDMI display). The picture,
//      192 or 212 lines, is centred in it with the border colour above and below. Each line
//      is 320 pixels, the 256 dots of the picture and 32 each side, or 640 for the 512 dot
//      modes. A pixel is a colour number : a palette entry 0-15, or in GRAPHIC7 the colour
//      itself (GGGRRRBB). In the YJK modes the picture's lines are 320 RGB colours instead
//      (VDP_LINE_RGB). On the board this runs on core 1, in the display task.
//
//      Horizontal scroll (R#25-R#27) : the bitmap modes draw the part shown straight from
//      VRAM. The pattern modes draw the page, or both pages with SP2, into a buffer and copy
//      the part that is shown. Sprites are not scrolled. The text modes do not scroll.
//

#if defined(__GNUC__) && !defined(__clang__)                                        // Stop GCC making loops into memset()
#pragma GCC optimize("no-tree-loop-distribute-patterns")                            // calls, which are in flash.
#endif

#include "vdp_module.h"
#include "vdp_module_local.h"

#define BORDER_256      (32)                                                        // Border each side of 256 dots.

//
//      GRAPHIC7 sprite colours, which are fixed, as GGGRRRBB.
//
static uint8_t g7SpriteColours[16] = {
    0x00,0x01,0x0C,0x0D,0x60,0x61,0x6C,0x6D,0x9D,0x03,0x1C,0x1F,0xE0,0xE3,0xFC,0xFF
};

//
//      The sprites on a line : their dots, and the spans they cover (one for each sprite
//      shown, 8 at most), so only those dots are looked at and cleared afterwards. The dots
//      are all clear between lines.
//
#define SPRITE_DOT      (0x80)                                                      // Set in spriteColour[] where there is a dot.
static uint8_t spriteColour[256];                                                   // Sprite dots : SPRITE_DOT | colour, 0 none
static uint8_t spriteCollide[256];                                                  // Dots that can collide.
static uint8_t spriteChain[256];                                                    // The CC=0 sprite heading the run that drew a dot.
static int16_t spanFrom[8],spanTo[8];                                               // Dots covered by each sprite shown.
static int spanCount;
static uint8_t lineR2;                                                              // R#2 for the page being drawn.
static uint8_t pageBuffer[1024];                                                    // Pattern mode pages, when scrolled.

/**
 * @return     Lines in the picture, 192 or 212.
 */
int KEEPINRAM(VDPActiveLines)(void) {
    return (vdp.reg[9] & R9_LN) ? 212 : 192;
}

/**
 * @brief      Convert a 4 bit display adjust value (7 = left/up ... 0 ... 8 = right/down)
 *             to a signed offset, positive being left or up.
 */
static inline int _VDPAdjust(int v) {
    v &= 15;
    return (v < 8) ? v : v - 16;
}

/**
 * @return     Lines above the picture.
 */
int KEEPINRAM(VDPTopBorder)(void) {
    return (VDP_DISPLAY_LINES - VDPActiveLines()) / 2 - _VDPAdjust(vdp.reg[18] >> 4);
}

/**
 * @brief      Start a frame : change field, and work the blink timer.
 */
void KEEPINRAM(VDPStartFrame)(void) {
    vdp.oddField = !vdp.oddField;
    int on = vdp.reg[13] >> 4,off = vdp.reg[13] & 0x0F;
    if (on != 0 && off != 0) {                                                      // Blinking : each unit is 10 frames.
        if (--vdp.blinkCounter <= 0) {
            vdp.blinkOn = !vdp.blinkOn;
            vdp.blinkCounter = (vdp.blinkOn ? on : off) * 10;
        }
    }
}

/**
 * @brief      A line is being scanned out : set the vertical (F) and line (FH) interrupt flags.
 *
 * @param[in]  line  Line number, 0-239
 */
void KEEPINRAM(VDPBeamLine)(int line) {
    vdp.beamLine = line;
    #ifndef RUNTIME
    vdp.beamTime = COMClockMicroseconds();
    #endif
    int active = VDPActiveLines();
    int vl = line - VDPTopBorder();
    uint8_t s0 = 0,s1 = 0;
    if (vl == active) s0 = S0_F;                                                    // Just after the last line of the picture.
    if (vl >= 0 && vl < active && ((vl + vdp.reg[23]) & 0xFF) == vdp.reg[19]) s1 = S1_FH;
    if (s0 | s1) {
        uint32_t save = VDP_LOCK();
        vdp.status[0] |= s0;vdp.status[1] |= s1;
        VDP_UNLOCK(save);
    }
}

/**
 * @return     The colour of a pixel value, as RRRGGGBBB.
 *
 * @param[in]  index  The pixel value : a palette number, or in GRAPHIC7 GGGRRRBB.
 */
uint16_t KEEPINRAM(VDPGetColour)(int index) {
    if (VDPGetScreenMode() == VM_GRAPHIC7) {
        int b = index & 3;                                                          // Blue 0,2,4,7 of 7 (as openMSX,
        return (((index >> 2) & 7) << 6) | ((index >> 5) << 3) | ((b == 3) ? 7 : b * 2);   // measured on a turbo R).
    }
    const uint8_t *p = vdp.palette[index & 15];
    return (((p[0] >> 4) & 7) << 6) | ((p[1] & 7) << 3) | (p[0] & 7);
}

/**
 * @return     A number that changes whenever VDPGetColour() might give a different result.
 */
uint32_t KEEPINRAM(VDPColourVersion)(void) {
    return vdp.colourVersion;
}

/**
 * @brief      Get the address in a table, where the low bits of the base register act as
 *             a mask on the index (as on the TMS9918).
 *
 * @param[in]  mask       The base register, shifted into place, with 1s below it.
 * @param[in]  index      Index into the table
 * @param[in]  indexBits  Bits the index can use.
 */
static inline uint32_t _VDPTable(uint32_t mask,uint32_t index,uint32_t indexBits) {
    return mask & ((0x1FFFF & ~indexBits) | index);
}

//
//      The base registers as masks.
//
static inline uint32_t _NameMask(void) { return ((uint32_t)lineR2 << 10) | 0x3FF; }
static inline uint32_t _PatternMask(void) { return ((uint32_t)(vdp.reg[4] & 0x3F) << 11) | 0x7FF; }
static inline uint32_t _ColourMask(void) { return ((uint32_t)(vdp.reg[10] & 7) << 14) | ((uint32_t)vdp.reg[3] << 6) | 0x3F; }

/**
 * @brief      TEXT1 : 40 x 6 dot characters, 8 dots of border colour each side.
 */
static void KEEPINRAM(_VDPText1)(int y,uint8_t *p,const uint8_t *cmap) {
    uint8_t fg = cmap[vdp.reg[7] >> 4],bg = cmap[vdp.reg[7] & 15];
    uint32_t nm = _NameMask(),pm = _PatternMask();
    for (int i = 0;i < 8;i++) *p++ = bg;
    int row = (y >> 3) * 40;
    for (int col = 0;col < 40;col++) {
        uint8_t ch = vdpVRAM[_VDPTable(nm,(row + col + 0xC00) & 0xFFF,0xFFF)];       // Past 1024 (212 lines) as openMSX.
        uint8_t bits = vdpVRAM[_VDPTable(pm,ch * 8 + (y & 7),0x7FF)];
        for (int b = 0;b < 6;b++) { *p++ = (bits & 0x80) ? fg : bg;bits <<= 1; }
    }
    for (int i = 0;i < 8;i++) *p++ = bg;
}

/**
 * @brief      TEXT2 : 80 x 6 dot characters on 512 dots, 16 dots of border each side, with
 *             a blink attribute bit for each character.
 */
static void KEEPINRAM(_VDPText2)(int y,uint8_t *p,const uint8_t *cmap) {
    uint8_t fg = cmap[vdp.reg[7] >> 4],bg = cmap[vdp.reg[7] & 15];
    uint8_t bfg = cmap[vdp.reg[12] >> 4],bbg = cmap[vdp.reg[12] & 15];
    uint32_t nm = _NameMask(),pm = _PatternMask(),cm = _ColourMask();
    for (int i = 0;i < 16;i++) *p++ = bg;
    int row = (y >> 3) * 80;
    for (int col = 0;col < 80;col++) {
        uint8_t ch = vdpVRAM[_VDPTable(nm,row + col,0xFFF)];
        uint8_t bits = vdpVRAM[_VDPTable(pm,ch * 8 + (y & 7),0x7FF)];
        uint8_t f = fg,b = bg;
        if (vdp.blinkOn) {
            uint8_t attr = vdpVRAM[_VDPTable(cm,(row + col) >> 3,0x1FF)];
            if (attr & (0x80 >> (col & 7))) { f = bfg;b = bbg; }
        }
        for (int n = 0;n < 6;n++) { *p++ = (bits & 0x80) ? f : b;bits <<= 1; }
    }
    for (int i = 0;i < 16;i++) *p++ = bg;
}

/**
 * @brief      MULTICOLOUR : 4x4 blocks of colour.
 */
static void KEEPINRAM(_VDPMultiColour)(int y,uint8_t *p,const uint8_t *cmap) {
    uint32_t nm = _NameMask(),pm = _PatternMask();
    int row = (y >> 3) * 32,offset = ((y >> 3) & 3) * 2 + ((y >> 2) & 1);
    for (int col = 0;col < 32;col++) {
        uint8_t ch = vdpVRAM[_VDPTable(nm,row + col,0x3FF)];
        uint8_t c = vdpVRAM[_VDPTable(pm,ch * 8 + offset,0x7FF)];
        uint8_t left = cmap[c >> 4],right = cmap[c & 15];
        p[0] = p[1] = p[2] = p[3] = left;p[4] = p[5] = p[6] = p[7] = right;
        p += 8;
    }
}

/**
 * @brief      GRAPHIC1, GRAPHIC2 and GRAPHIC3 : 8x8 patterns. In G2 and G3 the screen is in
 *             thirds (a fourth for lines 192-211), each with its own patterns and colours.
 */
static void KEEPINRAM(_VDPPatterns)(int y,uint8_t *p,const uint8_t *cmap,bool graphic1) {
    uint32_t nm = _NameMask(),pm = _PatternMask(),cm = _ColourMask();
    int row = (y >> 3) * 32;
    uint32_t third = (uint32_t)(y >> 6) << 11;
    for (int col = 0;col < 32;col++) {
        uint8_t ch = vdpVRAM[_VDPTable(nm,row + col,0x3FF)];
        uint8_t bits,colour;
        if (graphic1) {
            bits = vdpVRAM[_VDPTable(pm,ch * 8 + (y & 7),0x7FF)];
            colour = vdpVRAM[_VDPTable(cm,ch >> 3,0x3F)];
        } else {
            uint32_t index = third | (ch << 3) | (y & 7);
            bits = vdpVRAM[_VDPTable(pm,index,0x1FFF)];
            colour = vdpVRAM[_VDPTable(cm,index,0x1FFF)];
        }
        uint8_t fg = cmap[colour >> 4],bg = cmap[colour & 15];
        for (int b = 0;b < 8;b++) { *p++ = (bits & 0x80) ? fg : bg;bits <<= 1; }
    }
}

/**
 * @return     R#2 for the even (left) or odd (right) page, A15 (bit 5) cleared or set.
 */
static inline uint8_t _VDPPageR2(uint8_t r2,int page) {
    return page ? r2 : (r2 & ~0x20);                                                // As the chip : the even page has A15
                                                                                    // clear, the odd one is R#2 as it is.
}

/**
 * @return     The start of a line of a page in the bitmap modes G4 to G7.
 *
 * @param[in]  mode  Screen mode
 * @param[in]  y     Line in the page, 0-255
 * @param[in]  r2    R#2, which chooses the page.
 */
static inline const uint8_t *_VDPBitmapLine(VDPSCREENMODE mode,int y,uint8_t r2) {
    if (mode == VM_GRAPHIC4 || mode == VM_GRAPHIC5) {                               // 128 bytes a line.
        uint32_t mask = ((uint32_t)r2 << 10) | 0x3FF;
        return &vdpVRAM[mask & (0x18000 | (y << 7))];
    }
    uint32_t mask = ((uint32_t)r2 << 11) | 0x7FF;                                   // 256 bytes a line.
    return &vdpVRAM[mask & (0x10000 | (y << 8))];
}

//
//      The dots of a byte in G4, G6 (2 dots) and G5 (4 dots), with colour 0 as the backdrop
//      (unless TP is set). Made again when the backdrop changes.
//
static uint16_t nibbleDots[256];                                                    // G4, G6 : first dot in the low byte.
static uint32_t crumbDots[256];                                                     // G5 : first dot in the low byte.
static int nibbleKey = -1,crumbKey = -1;

static void KEEPINRAM(_VDPMakeDotTables)(VDPSCREENMODE mode,const uint8_t *cmap,const uint8_t *cmapOdd) {
    if (mode == VM_GRAPHIC5) {
        int key = (cmap[0] << 8) | cmapOdd[0];
        if (key == crumbKey) return;
        crumbKey = key;
        for (int b = 0;b < 256;b++) {
            crumbDots[b] = cmap[b >> 6] | (cmapOdd[(b >> 4) & 3] << 8) |
                           (cmap[(b >> 2) & 3] << 16) | ((uint32_t)cmapOdd[b & 3] << 24);
        }
    } else {
        if (cmap[0] == nibbleKey) return;
        nibbleKey = cmap[0];
        for (int b = 0;b < 256;b++) nibbleDots[b] = cmap[b >> 4] | (cmap[b & 15] << 8);
    }
}

/**
 * @brief      Draw bytes of a line in the bitmap modes G4 to G7.
 *
 * @param[in]  mode     Screen mode
 * @param[in]  src      The bytes
 * @param[in]  count    How many
 * @param      p        Where the dots go : 2, 4, 2 or 1 a byte (G4, G5, G6, G7).
 *
 * G4 to G6 use the dot tables, which must be made first (_VDPMakeDotTables).
 */
static void KEEPINRAM(_VDPBitmapBytes)(VDPSCREENMODE mode,const uint8_t *src,int count,uint8_t *p) {
    switch(mode) {
        case VM_GRAPHIC5:                                                           // 2 bits a dot.
            if (((uintptr_t)p & 3) == 0) {
                uint32_t *w = (uint32_t *)(void *)p;
                for (int i = 0;i < count;i++) w[i] = crumbDots[src[i]];
            } else {
                for (int i = 0;i < count;i++) {
                    uint32_t d = crumbDots[src[i]];
                    p[0] = d;p[1] = d >> 8;p[2] = d >> 16;p[3] = d >> 24;p += 4;
                }
            }
            break;
        case VM_GRAPHIC7:                                                           // 8 bits a dot, never transparent
            memcpy(p,src,count);                                                    // (as openMSX : 0 is black).
            break;
        default:                                                                    // G4 and G6 : 4 bits a dot.
            if (((uintptr_t)p & 1) == 0) {
                uint16_t *w = (uint16_t *)(void *)p;
                for (int i = 0;i < count;i++) w[i] = nibbleDots[src[i]];
            } else {
                for (int i = 0;i < count;i++) {
                    uint16_t d = nibbleDots[src[i]];
                    p[0] = d;p[1] = d >> 8;p += 2;
                }
            }
            break;
    }
}

/**
 * @brief      Draw a line of the bitmap modes G4 to G7, scrolled horizontally, straight
 *             from VRAM : the bytes shown, wrapping round the page (or onto the other page
 *             with SP2). In G4 and G5 the picture can start half way through a byte ; then
 *             the dot(s) before it are drawn into the border, which is drawn afterwards.
 *
 * @param[in]  mode     Screen mode
 * @param[in]  y        Line in the page, 0-255
 * @param      p        Where the 256 or 512 dots go
 * @param[in]  shift    How far it is moved left, in 256 dot units
 * @param[in]  pages    1, or 2 with SP2
 * @param[in]  r2       R#2, for the page.
 */
static void KEEPINRAM(_VDPBitmap)(VDPSCREENMODE mode,int y,uint8_t *p,int shift,int pages,uint8_t r2,
                                  const uint8_t *cmap,const uint8_t *cmapOdd) {
    bool half = (mode == VM_GRAPHIC4 || mode == VM_GRAPHIC5);                       // 128 bytes a line, 2 units a byte.
    int lineBytes = half ? 128 : 256;
    int dotsPerByte = (mode == VM_GRAPHIC5) ? 4 : (mode == VM_GRAPHIC7) ? 1 : 2;
    int byte = half ? shift >> 1 : shift,count = lineBytes;
    if (half && (shift & 1)) {                                                      // Starts half way through a byte.
        p -= dotsPerByte / 2;
        count++;
    }
    int total = lineBytes * pages;
    if (mode != VM_GRAPHIC7) _VDPMakeDotTables(mode,cmap,cmapOdd);
    while (count > 0) {                                                             // Up to 3 runs, split where it wraps.
        int page = byte / lineBytes,offset = byte % lineBytes;
        int n = lineBytes - offset;
        if (n > count) n = count;
        const uint8_t *src = _VDPBitmapLine(mode,y,(pages == 2) ? _VDPPageR2(r2,page) : r2) + offset;
        _VDPBitmapBytes(mode,src,n,p);
        p += n * dotsPerByte;count -= n;
        byte = (byte + n) % total;
    }
}

/**
 * @brief      Work out the sprites on a line, into spriteColour[]. Sets the collision
 *             and 5th (9th) sprite flags.
 *
 * @param[in]  y     Line, in the same terms as sprite Y (after vertical scroll)
 * @param[in]  mode2 Sprite mode 2 (G3-G7) rather than 1.
 *
 * @return     true if there are any sprite dots on the line.
 */
static bool KEEPINRAM(_VDPSprites)(int y,bool mode2) {
    uint32_t base = (((uint32_t)vdp.reg[11] << 15) | ((uint32_t)vdp.reg[5] << 7) | 0x7F) & 0x1FFFF;
    uint32_t keep = mode2 ? 0x1FC00 : 0x1FF80;                                      // As the chip : an address is the base
                                                                                    // ANDed with the index (the low bits of
                                                                                    // R#5 mask it) ; mode 2's attributes are
                                                                                    // at index 512, colours at 0.
    uint32_t patterns = ((uint32_t)vdp.reg[6] & 0x3F) << 11;
    int size = (vdp.reg[1] & R1_SI) ? 16 : 8,mag = (vdp.reg[1] & R1_MAG) ? 2 : 1;
    int maxSprites = mode2 ? 8 : 4,terminator = mode2 ? 216 : 208;
    bool tp = (vdp.reg[8] & R8_TP) != 0;
    int shown = 0,sprite;
    bool any = false,haveCC0 = false,collision = false;
    int head = 0;                                                                   // The last CC=0 sprite.
    int collideX = 0,overflow = -1;

    spanCount = 0;
    for (sprite = 0;sprite < 32;sprite++) {
        const uint8_t *a = &vdpVRAM[base & (keep | ((mode2 ? 0x200 : 0) + sprite * 4))];
        if (a[0] == terminator) break;                                              // End of the sprite table.
        int line = (y - a[0] - 1) & 0xFF;                                           // Line within the sprite.
        if (line >= size * mag) continue;
        if (shown == maxSprites) {                                                  // 5th (9th) sprite : not shown, but the
            if (overflow < 0) overflow = sprite;                                    // table is still looked through.
            continue;
        }
        shown++;
        line /= mag;
        int colour,early;
        bool cc = false,canCollide = true;
        if (mode2) {
            uint8_t c = vdpVRAM[base & (keep | (sprite * 16 + line))];
            colour = c & 15;early = c & 0x80;cc = (c & 0x40) != 0;
            canCollide = (c & 0x20) == 0 && !cc && (colour != 0 || tp);
            if (cc && !haveCC0) continue;                                           // CC with no sprite before it : not shown.
            if (!cc) { haveCC0 = true;head = sprite; }
        } else {
            colour = a[3] & 15;early = a[3] & 0x80;
            canCollide = (colour != 0 || tp);                                       // V99x8 : colour 0 collides only with TP.
        }
        bool visible = (colour != 0 || tp);
        uint32_t pAddr = patterns + (a[2] & (size == 16 ? 0xFC : 0xFF)) * 8 + line;
        uint16_t bits = vdpVRAM[pAddr & 0x1FFFF] << 8;
        if (size == 16) bits |= vdpVRAM[(pAddr + 16) & 0x1FFFF];
        int x = a[1] - (early ? 32 : 0);
        int from = (x < 0) ? 0 : x,to = x + size * mag;                             // The dots it covers.
        if (to > 256) to = 256;
        if (from < to) { spanFrom[spanCount] = from;spanTo[spanCount] = to;spanCount++; }
        for (int i = 0;i < size;i++,bits <<= 1) {
            if ((bits & 0x8000) == 0) continue;
            for (int m = 0;m < mag;m++) {
                int sx = x + i * mag + m;
                if (sx < 0 || sx > 255) continue;
                if (canCollide) {
                    if (spriteCollide[sx] && (!collision || sx < collideX)) {      // The leftmost on the line.
                        collision = true;collideX = sx;
                    }
                    spriteCollide[sx] = 1;
                }
                if (!visible) continue;
                if (spriteColour[sx] == 0) {                                        // The higher priority one shows,
                    spriteColour[sx] = SPRITE_DOT | colour;spriteChain[sx] = head;
                    any = true;
                } else if (cc && spriteChain[sx] == head) {                         // but CC ORs into a dot of its own run
                    spriteColour[sx] |= colour;                                     // (the CC=0 sprite before it and the
                }                                                                   // CC sprites between, as openMSX).
            }
        }
    }
    uint32_t save = VDP_LOCK();
    if ((vdp.status[0] & (S0_F | S0_5S)) == 0 && overflow >= 0) {                   // 5S only latches while F is clear (as
        vdp.status[0] = (vdp.status[0] & S0_C) | S0_5S | overflow;                  // the TMS9918, and openMSX) ; it and its
    }                                                                               // number stay until read.
    if ((vdp.status[0] & S0_5S) == 0) {                                             // Otherwise the last sprite looked at.
        vdp.status[0] = (vdp.status[0] & (S0_F | S0_C)) | ((sprite > 31) ? 31 : sprite);
    }
    if (collision) {
        if ((vdp.status[0] & S0_C) == 0) {                                          // Collision position, as S#3-S#6 give it
            int cx = collideX + 12,cy = ((y - vdp.reg[23]) & 0xFF) + 7;            // (the line on the screen, not scrolled :
                                                                                    // + 7 here is openMSX's + 8 on its line).
            vdp.status[3] = cx & 0xFF;vdp.status[4] = (cx >> 8) & 1;
            vdp.status[5] = cy & 0xFF;vdp.status[6] = (cy >> 8) & 3;
        }
        vdp.status[0] |= S0_C;
    }
    VDP_UNLOCK(save);
    return any;
}

/**
 * @brief      Clear the sprite dots of a line, for the next.
 */
static void KEEPINRAM(_VDPSpritesClear)(void) {
    for (int n = 0;n < spanCount;n++) {
        for (int x = spanFrom[n];x < spanTo[n];x++) { spriteColour[x] = 0;spriteCollide[x] = 0; }
    }
    spanCount = 0;
}

/**
 * @brief      Fill pixels with the border colour.
 */
static void KEEPINRAM(_VDPBorder)(uint8_t *p,int from,int to,VDPSCREENMODE mode) {
    if (mode == VM_GRAPHIC5) {                                                      // G5 : tiled from 2 colours.
        uint8_t even = (vdp.reg[7] >> 2) & 3,odd = vdp.reg[7] & 3;
        for (int i = from;i < to;i++) p[i] = (i & 1) ? odd : even;
    } else {
        uint8_t c = (mode == VM_GRAPHIC7) ? vdp.reg[7] : (vdp.reg[7] & 15);
        for (int i = from;i < to;i++) p[i] = c;
    }
}

/**
 * @brief      Get the horizontal scroll (R#25 SP2, R#26 and R#27).
 *
 * @param[in]  mode   Screen mode
 * @param[out] pages  Pages across : 1, or 2 with SP2.
 *
 * @return     How far the picture is moved left, in 256 dot units (2 dots in G5 and G6),
 *             0 to 256*pages-1 : R#26 only. R#27 moves it 0-7 dots right, which the
 *             callers do (_VDPFineScroll()), the dots it leaves showing the border.
 */
static int KEEPINRAM(_VDPHorizontalScroll)(VDPSCREENMODE mode,int *pages) {
    *pages = 1;
    if (mode == VM_TEXT1 || mode == VM_TEXT2) return 0;                             // The text modes don't scroll (R#26).
    if (vdp.reg[25] & R25_SP2) *pages = 2;
    int coarse = vdp.reg[26] & ((*pages == 2) ? 0x3F : 0x1F);                       // 8 dots left, H08 only used with SP2
    return coarse * 8;
}

/**
 * @return     R#27 : the picture is moved this many dots (of 256) right, in every mode.
 */
static inline int _VDPFineScroll(void) {
    return vdp.reg[27] & 7;
}

/**
 * @brief      Draw a line of one page of the picture in the text and pattern modes, as
 *             chosen by lineR2.
 */
static void KEEPINRAM(_VDPDrawPage)(VDPSCREENMODE mode,int y,uint8_t *p,const uint8_t *cmap) {
    switch(mode) {
        case VM_TEXT1:          _VDPText1(y,p,cmap);break;
        case VM_TEXT2:          _VDPText2(y,p,cmap);break;
        case VM_MULTICOLOUR:    _VDPMultiColour(y,p,cmap);break;
        case VM_GRAPHIC1:       _VDPPatterns(y,p,cmap,true);break;
        default:                _VDPPatterns(y,p,cmap,false);break;                 // G2, G3
    }
}

// *******************************************************************************************
//
//      The YJK modes (G7 with YJK set in R#25) : SCREEN 12, and with YAE SCREEN 10 and 11.
//
//      Each 4 dots (from a VRAM address that is a multiple of 4) share J and K, 6 bit signed
//      numbers in the low 3 bits of their bytes (KL KH JL JH), and each has its own Y in the
//      top 5 bits. R = Y+J, G = Y+K, B = (5Y-2J-K)/4, each limited to 0-31. With YAE, bit 3
//      is an attribute : when set, the top 4 bits are a palette colour instead.
//
//      The border, and the left 8 dots with MSK, are palette colour R#7 & 15 (as openMSX,
//      not a G7 colour) ; the sprites use the palette.
//
//      These lines are drawn as three channels (blue, green, red) of 320 words, each word
//      chosen by the 5 bit level from a table the caller gives. VDPRenderLine() gives the
//      levels themselves and makes them into RGB555.
//
// *******************************************************************************************

static const uint32_t *yjkLevels = NULL;                                            // The table yjkLimit was made for,
static uint32_t yjkLimit[128];                                                      // n+32 -> levels[n limited to 0-31]

/**
 * @return     A 3 bit level as 5 bits.
 */
static inline int _VDPLevel5(int v) {
    return (v << 2) | (v >> 1);
}

/**
 * @brief      Work out the position of a line of the picture.
 *
 * @param[in]  line   Line, 0-239
 * @param[in]  scale  1, or 2 in the 512 dot modes
 * @param[out] left   Where the picture starts, after the border.
 * @param[out] y      Line in the page, 0-255
 * @param[out] r2     R#2, for the page (G4-G7 page alternation)
 * @param[in]  bitmap A bitmap mode (G4-G7), which has page alternation.
 *
 * @return     false if the line is border, or the display is blanked.
 */
static bool KEEPINRAM(_VDPPictureLine)(int line,int scale,int *left,int *y,uint8_t *r2,bool bitmap) {
    int vl = line - VDPTopBorder();
    if (vl < 0 || vl >= VDPActiveLines() || (vdp.reg[1] & R1_BL) == 0) return false;
    *left = (BORDER_256 - _VDPAdjust(vdp.reg[18])) * scale;                        // Horizontal adjust.
    *y = (vl + vdp.reg[23]) & 0xFF;                                                 // Vertical scroll.
    bool evenPage = false;                                                          // G4-G7 page alternation.
    if (vdp.reg[13] >> 4) evenPage = vdp.blinkOn;
    if ((vdp.reg[9] & R9_EO) && !vdp.oddField) evenPage = true;
    *r2 = (bitmap && evenPage) ? (vdp.reg[2] & ~0x20) : vdp.reg[2];
    return true;
}

/**
 * @return     true if a line is a line of a YJK mode, which VDPRenderLine() gives as
 *             VDP_LINE_RGB, and VDPRenderLineLevels() can draw. All of them are, the
 *             border lines too, as the border is a palette colour, which a G7 line can't show.
 *
 * @param[in]  line  Line, 0-239
 */
bool KEEPINRAM(VDPLineIsRGB)(int line) {
    (void)line;
    return VDPGetScreenMode() == VM_GRAPHIC7 && (vdp.reg[25] & R25_YJK) != 0;
}

/**
 * @brief      Draw a line of a YJK mode's picture (VDPLineIsRGB() true) as three channels.
 *
 * @param[in]  line      Line, 0-239
 * @param      channels  Blue, green and red, 320 words each, one after the other.
 * @param[in]  levels    The word for each level, 0-31. It must stay the same table.
 */
void KEEPINRAM(VDPRenderLineLevels)(int line,uint32_t *channels,const uint32_t *levels) {
    uint32_t *chB = channels,*chG = channels + 320,*chR = channels + 640;
    int left = BORDER_256,y = 0;
    uint8_t r2 = vdp.reg[2];
    bool picture = _VDPPictureLine(line,1,&left,&y,&r2,true);
    if (levels != yjkLevels) {                                                      // Levels, limited to 0-31.
        yjkLevels = levels;
        for (int i = 0;i < 128;i++) yjkLimit[i] = levels[(i < 32) ? 0 : (i > 63) ? 31 : i - 32];
    }
    uint32_t palB[16],palG[16],palR[16];                                            // The palette, and the border (a G7 colour)
    for (int i = 0;i < 16;i++) {
        const uint8_t *pe = vdp.palette[i];
        palB[i] = levels[_VDPLevel5(pe[0] & 7)];palG[i] = levels[_VDPLevel5(pe[1] & 7)];
        palR[i] = levels[_VDPLevel5((pe[0] >> 4) & 7)];
    }
    int c7 = vdp.reg[7] & 15;                                                       // The border is a palette colour in
    uint32_t bordB = palB[c7],bordG = palG[c7],bordR = palR[c7];                    // the YJK modes (as openMSX).
    if (!picture) {                                                                 // Border, or blanked : all border.
        for (int x = 0;x < 320;x++) { chB[x] = bordB;chG[x] = bordG;chR[x] = bordR; }
        return;
    }

    int pages,shift = _VDPHorizontalScroll(VM_GRAPHIC7,&pages);                     // The groups the dots shown are in,
    int total = 256 * pages,byte = shift & ~3,skip = shift & 3;                     // which never cross a page edge.
    int count = (256 + skip + 3) & ~3;
    int fine = _VDPFineScroll();
    int x = left + fine - skip;                                                     // The dots before the picture go in the
    uint8_t attribute = (vdp.reg[25] & R25_YAE) ? 0x08 : 0x00;
    bool tp = (vdp.reg[8] & R8_TP) != 0;                      // border, which is drawn afterwards.
    const uint32_t *limit = yjkLimit + 32;
    while (count > 0) {                                                             // Up to 3 runs, split where it wraps.
        int page = byte >> 8,offset = byte & 255,n = 256 - offset;
        if (n > count) n = count;
        const uint8_t *src = _VDPBitmapLine(VM_GRAPHIC7,y,(pages == 2) ? _VDPPageR2(r2,page) : r2) + offset;
        for (int g = 0;g < n;g += 4,src += 4) {
            int k = (src[0] & 7) | ((src[1] & 7) << 3),j = (src[2] & 7) | ((src[3] & 7) << 3);
            k = (k ^ 32) - 32;j = (j ^ 32) - 32;                                    // 6 bit signed.
            const uint32_t *limR = limit + j,*limG = limit + k;
            int jb = 2 - 2 * j - k;
            for (int i = 0;i < 4;i++,x++) {
                uint32_t v = src[i];
                if (v & attribute) {                                                // Attribute : a palette colour, 0
                    v >>= 4;                                                        // the backdrop unless TP is set.
                    if (v == 0 && !tp) { chB[x] = bordB;chG[x] = bordG;chR[x] = bordR; }
                    else { chB[x] = palB[v];chG[x] = palG[v];chR[x] = palR[v]; }
                } else {
                    int yv = v >> 3;
                    chR[x] = limR[yv];chG[x] = limG[yv];chB[x] = limit[(5 * yv + jb) >> 2];
                }
            }
        }
        count -= n;byte = (byte + n) % total;
    }
    for (x = 0;x < left + fine;x++) { chB[x] = bordB;chG[x] = bordG;chR[x] = bordR; }   // The borders (R#27's too).
    for (x = left + 256;x < 320;x++) { chB[x] = bordB;chG[x] = bordG;chR[x] = bordR; }

    if ((vdp.reg[8] & R8_SPD) == 0) {                                               // Sprites, from the palette.
        if (_VDPSprites(y,true)) {
            for (int n = 0;n < spanCount;n++) {
                for (x = spanFrom[n];x < spanTo[n];x++) {
                    int c = spriteColour[x];
                    if (c != 0) { c &= 15;chB[left + x] = palB[c];chG[left + x] = palG[c];chR[left + x] = palR[c]; }
                }
            }
        }
        _VDPSpritesClear();
    }
    int mask = (vdp.reg[25] & R25_MSK) ? 8 : fine;                                  // Mask the left 8 dots, or R#27's
    for (x = left;x < left + mask;x++) { chB[x] = bordB;chG[x] = bordG;chR[x] = bordR; }   // (no sprites there).
}

/**
 * @brief      Draw a line of a YJK mode's picture as RGB555 colours.
 *
 * @return     VDP_LINE_RGB
 */
static int _VDPLineRGB(int line,uint8_t *pixels) {
    static uint32_t identity[32],channels[3 * 320];
    if (identity[31] == 0) for (int i = 0;i < 32;i++) identity[i] = i;
    VDPRenderLineLevels(line,channels,identity);
    uint16_t *p = (uint16_t *)(void *)pixels;
    for (int x = 0;x < 320;x++) p[x] = (channels[640 + x] << 10) | (channels[320 + x] << 5) | channels[x];
    return VDP_LINE_RGB;
}

/**
 * @brief      Draw one line of the display.
 *
 * @param[in]  line    Line, 0-239
 * @param      pixels  Where the pixels go, VDP_LINE_MAX of them.
 *
 * @return     Pixels in the line, 320 or 640, or VDP_LINE_RGB : 320 RGB555 colours.
 */
int KEEPINRAM(VDPRenderLine)(int line,uint8_t *pixels) {
    if (VDPLineIsRGB(line)) return _VDPLineRGB(line,pixels);
    VDPSCREENMODE mode = VDPGetScreenMode();
    bool wide = (mode == VM_TEXT2 || mode == VM_GRAPHIC5 || mode == VM_GRAPHIC6);
    int scale = wide ? 2 : 1,width = (256 + 2 * BORDER_256) * scale;
    bool known = (mode == VM_GRAPHIC1 || mode == VM_TEXT1 || mode == VM_MULTICOLOUR || mode == VM_GRAPHIC2 ||
                  mode == VM_GRAPHIC3 || mode == VM_TEXT2 || mode == VM_GRAPHIC4 || mode == VM_GRAPHIC5 ||
                  mode == VM_GRAPHIC6 || mode == VM_GRAPHIC7);
    bool bitmap = (mode == VM_GRAPHIC4 || mode == VM_GRAPHIC5 || mode == VM_GRAPHIC6 || mode == VM_GRAPHIC7);
    int left,y;
    uint8_t r2;
    if (!known || !_VDPPictureLine(line,scale,&left,&y,&r2,bitmap)) {               // Border, or blanked.
        _VDPBorder(pixels,0,width,mode);
        return width;
    }
    uint8_t *p = pixels + left;

    uint8_t cmap[16],cmapOdd[16];                                                   // Colour 0 is the backdrop unless TP is set.
    for (int i = 0;i < 16;i++) cmap[i] = cmapOdd[i] = i;
    if ((vdp.reg[8] & R8_TP) == 0) {
        if (mode == VM_GRAPHIC5) { cmap[0] = (vdp.reg[7] >> 2) & 3;cmapOdd[0] = vdp.reg[7] & 3; }
        else cmap[0] = cmapOdd[0] = vdp.reg[7] & 15;
    }

    int pages,shift = _VDPHorizontalScroll(mode,&pages);
    int fine = _VDPFineScroll() * scale;
    uint8_t *q = p + fine;                                                          // The background, moved right (into the
    if (bitmap) {                                                                   // right border, drawn afterwards).
        _VDPBitmap(mode,y,q,shift,pages,r2,cmap,cmapOdd);
    } else if (shift == 0) {                                                        // Not scrolled : straight to the line.
        lineR2 = (pages == 2) ? _VDPPageR2(r2,0) : r2;
        _VDPDrawPage(mode,y,q,cmap);
    } else {                                                                        // Scrolled : the page(s), then the part shown.
        for (int page = 0;page < pages;page++) {
            lineR2 = (pages == 2) ? _VDPPageR2(r2,page) : r2;
            _VDPDrawPage(mode,y,pageBuffer + page * 256 * scale,cmap);
        }
        int total = 256 * scale * pages,dots = 256 * scale,first = total - shift * scale;
        if (first > dots) first = dots;                                             // Dots before it wraps round.
        const uint8_t *src = pageBuffer + shift * scale;
        for (int x = 0;x < first;x++) q[x] = src[x];
        for (int x = first;x < dots;x++) q[x] = pageBuffer[x - first];
    }
    _VDPBorder(pixels,0,left + fine,mode);                                                 // The borders, after the picture, as G4
    _VDPBorder(pixels,left + 256 * scale,width,mode);                               // and G5 can draw into them.

    if (mode != VM_TEXT1 && mode != VM_TEXT2 && (vdp.reg[8] & R8_SPD) == 0) {      // Sprites.
        bool mode2 = !(mode == VM_GRAPHIC1 || mode == VM_GRAPHIC2 || mode == VM_MULTICOLOUR);
        if (_VDPSprites(y,mode2)) {
            for (int n = 0;n < spanCount;n++) {                                     // Put the sprites on the line.
                for (int x = spanFrom[n];x < spanTo[n];x++) {
                    int c = spriteColour[x];
                    if (c == 0) continue;
                    switch(mode) {
                        case VM_GRAPHIC7: p[x] = g7SpriteColours[c & 15];break;
                        case VM_GRAPHIC5: p[x*2] = (c >> 2) & 3;p[x*2+1] = c & 3;break;// Tiled from 2 colours.
                        case VM_GRAPHIC6: p[x*2] = p[x*2+1] = c & 15;break;
                        default:          p[x] = c & 15;break;
                    }
                }
            }
        }
        _VDPSpritesClear();
    }
    if (vdp.reg[25] & R25_MSK) _VDPBorder(p,0,8 * scale,mode);                      // Mask the left 8 dots (16 in G5, G6).
    else if (fine != 0) _VDPBorder(p,0,fine,mode);                                  // No sprites in R#27's dots (as openMSX).
    return width;
}
