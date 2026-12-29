// Proportional text (text.h). A line is rendered in pieces into scratch1k: [w, h] header + bitmap, the layout the
// drivers' loadRawBitmap() takes (lines of whole bytes, MSB = lowest panel x), then sent to one colour plane.
// Pixels outside the glyphs' ink are written as 0, so a line replaces what was under its box in that plane.
#include "text.h"

#include <string.h>

#ifdef TXT_HOST  // fonts/preview.sh: built on a PC with a stand-in panel
void loadRawBitmap(uint8_t *bmp, uint16_t x, uint16_t y, bool color);
#else
#include "screen.h"
#endif
#include "store.h"  // scratch1k
#include "tagtype.h"
#include "fonts/fonts.h"

const struct txtFont __code *const __code txtSmall = FONT_SMALL;
const struct txtFont __code *const __code txtLarge = FONT_LARGE;

#if SCREEN_WIDTH < SCREEN_HEIGHT  // portrait-native buffer: landscape picture (2.9", 2.6", 2.7")
#define ROTATED 1
#define PIC_W SCREEN_HEIGHT
#define PIC_H SCREEN_WIDTH
#else
#define ROTATED 0
#define PIC_W SCREEN_WIDTH
#define PIC_H SCREEN_HEIGHT
#endif
#define BUF_MAX 1022  // scratch1k minus the 2-byte header

// state of the line being drawn (xdata: internal RAM is full)
static const struct txtFont __code *__xdata tFont;
static const char *__xdata tStr;
static int16_t __xdata tX;              // pen start, picture column
static uint16_t __xdata tY;             // font top, picture row
static uint16_t __xdata tC0, tC1;       // piece: picture columns [tC0, tC1)
static uint16_t __xdata tR0, tR1;       // piece: picture rows [tR0, tR1)
static uint8_t __xdata tBpl;            // bitmap bytes per line
static const struct txtGlyph __code *__xdata tG;
static const uint8_t __code *__xdata tBits;

// the glyph for c: sets tG and tBits; false if the font does not have it
static bool find(char c) {
    static uint8_t __xdata i;
    static uint16_t __xdata off;
    off = 0;
    for (i = 0; i < tFont->count; i++) {
        if (tFont->chars[i] == c) {
            tG = &tFont->glyphs[i];
            tBits = tFont->bits + off;
            return true;
        }
        off += tFont->glyphs[i].len;
    }
    return false;
}

static uint8_t advance(char c) {
    if (find(c)) return tG->adv;
    return tFont->height / 3;  // not in the font: a space
}

uint16_t txtWidth(const struct txtFont __code *f, const char *s) {
    static uint16_t __xdata w;
    tFont = f;
    w = 0;
    while (*s) w += advance(*s++);
    return w;
}

uint8_t txtSlot(const struct txtFont __code *f) {
#if ROTATED
    return (f->height + 1 + 7) & ~7;  // whole bytes of rows, at least one blank row
#else
    return f->height + f->height / 5;  // the line and a gap
#endif
}

static void plot(uint16_t c, uint16_t r) {
    static uint16_t __xdata i;
    if (c < tC0 || c >= tC1 || r < tR0 || r >= tR1) return;
#if ROTATED
    // bitmap line = picture column, from the right (panel y = PIC_W - 1 - column); bytes = picture rows
    i = (uint16_t)(tC1 - 1 - c) * tBpl + ((r - tR0) >> 3);
    scratch1k[2 + i] |= 0x80 >> ((r - tR0) & 7);
#else
    i = (uint16_t)(r - tR0) * tBpl + ((c - tC0) >> 3);
    scratch1k[2 + i] |= 0x80 >> ((c - tC0) & 7);
#endif
}

// run-length decode the glyph tG at picture (gx, gy), plotting its ink
static void glyph(int16_t gx, uint16_t gy) {
    static uint16_t __xdata n, x, y;
    static uint8_t __xdata k, b, run, ink;
    static const uint8_t __code *__xdata p;
    if (!tG->w) return;
    if (gx + tG->w <= (int16_t)tC0 || gx >= (int16_t)tC1 || gy + tG->h <= tR0 || gy >= tR1) return;  // not in this piece
    p = tBits;
    n = (uint16_t)tG->w * tG->h;
    x = 0;
    y = 0;
    ink = 0;
    k = 0;
    while (n) {
        if (!(k & 1)) b = *p++;
        run = (k & 1) ? (b & 15) : (b >> 4);
        k++;
        if (run > n) run = n;
        n -= run;
        while (run--) {
            if (ink && gx + (int16_t)x >= 0) plot(gx + x, gy + y);
            if (++x == tG->w) {
                x = 0;
                y++;
            }
        }
        if (((k & 1) ? (b >> 4) : (b & 15)) != 15) ink ^= 1;  // the nibble just used: 15 = no colour change
    }
}

static void renderPiece(void) {
    static int16_t __xdata pen;
    static const char *__xdata s;
    memset(scratch1k + 2, 0, BUF_MAX);
    pen = tX;
    for (s = tStr; *s; s++) {
        if (find(*s)) {
            glyph(pen + tG->x0, tY + tG->y0);
            pen += tG->adv;
        } else {
            pen += tFont->height / 3;
        }
        if (pen >= (int16_t)tC1) break;
    }
}

void txtDraw(const struct txtFont __code *f, int16_t x, uint16_t y, bool red, const char *s) {
    static uint16_t __xdata left, right, n;
    left = x < 0 ? 0 : x;
    right = x + txtWidth(f, s);  // sets tFont
    if (right > PIC_W) right = PIC_W;
    if (left >= right) return;
    tStr = s;
    tX = x;
    tY = y;
#if ROTATED
    // rows: whole bytes from y & ~7; columns: one bitmap line each, pieces of at most 255 lines
    tR0 = y & ~7;
    tBpl = (y - tR0 + f->height + 7) >> 3;
    tR1 = tR0 + (uint16_t)tBpl * 8;
    if (tR1 > PIC_H) {
        tR1 = PIC_H & ~7;
        tBpl = (tR1 - tR0) >> 3;
    }
    if (!tBpl) return;
    n = BUF_MAX / tBpl;
    if (n > 255) n = 255;
    for (tC0 = left; tC0 < right; tC0 = tC1) {
        tC1 = tC0 + n < right ? tC0 + n : right;
        renderPiece();
        scratch1k[0] = tBpl * 8;
        scratch1k[1] = tC1 - tC0;
        loadRawBitmap(scratch1k, tR0, PIC_W - tC1, red);
    }
#else
    // columns: whole bytes from x & ~7, pieces of at most 248; rows: one bitmap line each
    left &= ~7;
    right = (right + 7) & ~7;
    if (right > PIC_W) right = PIC_W & ~7;
    for (tC0 = left; tC0 < right; tC0 = tC1) {
        tC1 = tC0 + 248 < right ? tC0 + 248 : right;
        tBpl = (tC1 - tC0) >> 3;
        n = BUF_MAX / tBpl;
        for (tR0 = y; tR0 < y + f->height && tR0 < PIC_H; tR0 = tR1) {
            tR1 = tR0 + n;
            if (tR1 > y + f->height) tR1 = y + f->height;
            if (tR1 > PIC_H) tR1 = PIC_H;
            renderPiece();
            scratch1k[0] = tBpl * 8;
            scratch1k[1] = tR1 - tR0;
            loadRawBitmap(scratch1k, tC0, tR0, red);
        }
    }
#endif
}

void txtCentered(const struct txtFont __code *f, uint16_t y, bool red, const char *s) {
    txtDraw(f, ((int16_t)PIC_W - (int16_t)txtWidth(f, s)) / 2, y, red, s);
}
