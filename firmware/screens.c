// The text screens: lines centred across the picture and stacked about its middle, in the board's two fonts
// (text.h). Only text drawing here (no session handling), so fonts/preview.sh can build it on a PC.
#include "screens.h"

#include "tagtype.h"
#include "text.h"

#if SCREEN_WIDTH < SCREEN_HEIGHT
#define PIC_W SCREEN_HEIGHT
#define PIC_H SCREEN_WIDTH
#define ROTATED 1
#else
#define PIC_W SCREEN_WIDTH
#define PIC_H SCREEN_HEIGHT
#define ROTATED 0
#endif

static const struct txtFont __code *__xdata lf[6];
static bool __xdata lr[6];
static const char *__xdata ls[6];
static uint8_t __xdata ln;
static char __xdata mG1[10], mG2[10], mText[20];

static void add(const struct txtFont __code *f, bool red, const char *s) {
    lf[ln] = f;
    lr[ln] = red;
    ls[ln] = s;
    ln++;
}

// draw the lines added, the block centred vertically and moved by dy rows
static void stack(int16_t dy) {
    static uint8_t __xdata i;
    static int16_t __xdata y;
    y = 0;
    for (i = 0; i < ln; i++) y += txtSlot(lf[i]);
    y = ((int16_t)PIC_H - y) / 2 + dy;
#if ROTATED
    y &= ~7;
#endif
    if (y < 0) y = 0;
    for (i = 0; i < ln; i++) {
        txtCentered(lf[i], y, lr[i], ls[i]);
        y += txtSlot(lf[i]);
    }
    ln = 0;
}

static char hexDigit(uint8_t v) { return v < 10 ? '0' + v : 'A' + v - 10; }

void screenCode(const char __xdata *code, const uint8_t __xdata *mac) {
    static uint8_t __xdata i;
    for (i = 0; i < 4; i++) {  // "abcd-efgh", "ijkl-mnop"
        mG1[i] = code[i];
        mG1[5 + i] = code[4 + i];
        mG2[i] = code[8 + i];
        mG2[5 + i] = code[12 + i];
    }
    mG1[4] = mG2[4] = '-';
    mG1[9] = mG2[9] = 0;
    for (i = 0; i < 8; i++) {  // the MAC as the web UI shows it
        mText[2 * i] = hexDigit(mac[7 - i] >> 4);
        mText[2 * i + 1] = hexDigit(mac[7 - i] & 15);
    }
    mText[16] = 0;
    add(TXT_SMALL, false, "OEPL2 - pair this tag");
    add(TXT_LARGE, true, mG1);
    add(TXT_LARGE, true, mG2);
    add(TXT_SMALL, false, "Enter it in the web page");
    add(TXT_SMALL, false, mText);
    stack(0);
}

void screenPaired(uint8_t channel) {
    static char __xdata *p;
    p = mText;
    *p++ = 'c'; *p++ = 'h'; *p++ = 'a'; *p++ = 'n'; *p++ = 'n'; *p++ = 'e'; *p++ = 'l'; *p++ = ' ';
    if (channel >= 10) *p++ = '0' + channel / 10;
    *p++ = '0' + channel % 10;
    *p = 0;
    add(TXT_LARGE, false, "Paired!");
    add(TXT_SMALL, false, "Waiting for an image");
    add(TXT_SMALL, true, mText);
    stack(0);
}

void screenSleeping(uint8_t week) {
    add(TXT_LARGE, false, "Sleeping");
    if (txtWidth(TXT_SMALL, "Reboot the tag to continue") + 8 <= PIC_W) {
        add(TXT_SMALL, false, "Reboot the tag to continue");
    } else {
        add(TXT_SMALL, false, "Reboot the tag");
        add(TXT_SMALL, false, "to continue");
    }
    stack(((int16_t)(week % 5) - 2) * 8);  // a little higher or lower at every weekly refresh, against ghosting
}
