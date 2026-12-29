#ifndef _TEXT_H_
#define _TEXT_H_
// Proportional text in fonts made by fonts/mkfont.py, drawn into the 1 KB scratch buffer and sent to the panel with
// the driver's loadRawBitmap() (as the status icons are). Coordinates are picture coordinates: what the user sees,
// landscape on the portrait-native panels (2.9", 2.6", 2.7"). On those, a line covers whole bytes of 8 rows: it is
// drawn from (y & ~7), so lines must not share a byte row (txtSlot() rounds a line's height up to 8 there).
#include <stdbool.h>
#include <stdint.h>

struct txtGlyph {
    uint8_t adv;  // pen advance
    int8_t x0;    // ink box left of the pen
    uint8_t y0;   // ink box top below the font's top
    uint8_t w, h;
    uint8_t len;  // bytes of run-length data; a glyph's data follows the previous one's
};
struct txtFont {
    uint8_t height;  // rows from the highest to the lowest ink
    uint8_t count;
    const char __code *chars;
    const struct txtGlyph __code *glyphs;
    const uint8_t __code *bits;
};

uint16_t txtWidth(const struct txtFont __code *f, const char *s);
void txtDraw(const struct txtFont __code *f, int16_t x, uint16_t y, bool red, const char *s);
void txtCentered(const struct txtFont __code *f, uint16_t y, bool red, const char *s);  // centred across the picture
uint8_t txtSlot(const struct txtFont __code *f);  // rows a line of this font takes in a layout (incl. the gap)

// the board's two fonts (fonts/fonts.h, compiled into text.c only)
extern const struct txtFont __code *const __code txtSmall;
extern const struct txtFont __code *const __code txtLarge;
#define TXT_SMALL txtSmall
#define TXT_LARGE txtLarge
#endif
