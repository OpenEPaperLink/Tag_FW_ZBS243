// The text screens, in the layout the other OEPL2 tag firmwares (and OEPL1) use: a header at the top left, the
// content below it, the tag's MAC and firmware at the bottom. Lines that don't fit a small panel are left out, least
// important first. Only text drawing here (no session handling), so fonts/preview.sh can build it on a PC.
#include "store.h"
#include "screens.h"

#include "net.h"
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

#if PIC_W == 152
#define BOARD "Solum M2 1.54\""
#elif PIC_W == 212
#define BOARD "Solum M2 2.2\""
#elif PIC_W == 264
#define BOARD "Solum M2 2.7\""
#elif PIC_H == 152
#define BOARD "Solum M2 2.6\""
#elif PIC_W == 296
#define BOARD "Solum M2 2.9\""
#else
#define BOARD "Solum M2 4.2\""
#endif

#define MARGIN (PIC_W >= 264 ? 8 : 5)
#define TOP 2

static int16_t __xdata mY;
static char __xdata mG1[10], mG2[10], mMac[20], mFw[16];

// macros, not functions: the 8051's internal RAM has no room for more parameters on this call path
#if ROTATED
#define row(y) (((y) + 7) & ~7)  // on the portrait-native panels a line starts on a whole byte of rows
#else
#define row(y) (y)
#endif
// line(): one line at the left margin, then down by its slot; its inputs go through xdata, not parameters
static const struct txtFont __code *__xdata mLf;
static bool __xdata mLr;
static const char *__xdata mLs;
static void lineX(void) {
    txtDraw(mLf, MARGIN, mY, mLr, mLs);
    mY += txtSlot(mLf);
}
#define line(f, red, s) do { mLf = (f); mLr = (red); mLs = (s); lineX(); } while (0)

static char hexDigit(uint8_t v) { return v < 10 ? '0' + v : 'A' + v - 10; }

// the header: 2 = "OpenEPaperLink" large with the board below it in red; 1 = both small, on two lines; 0 = one
// small line, with the board after it when that fits across
#define bigHeader() (txtWidth(TXT_LARGE, "OpenEPaperLink") + 2 * MARGIN <= PIC_W)
#define boardBeside() (txtWidth(TXT_SMALL, "OpenEPaperLink " BOARD) + 2 * MARGIN <= PIC_W)
#define headerRows(big) (row(TOP) + ((big) == 2 ? txtSlot(TXT_LARGE) + txtSlot(TXT_SMALL) : \
                                     (big) == 1 ? 2 * txtSlot(TXT_SMALL) : txtSlot(TXT_SMALL)))
static uint8_t __xdata mBig;
static void header(void) {
#define big mBig
    mY = row(TOP);
    if (big == 2) {
        line(TXT_LARGE, false, "OpenEPaperLink");
        line(TXT_SMALL, true, BOARD);
    } else if (big == 1) {
        line(TXT_SMALL, false, "OpenEPaperLink");
        line(TXT_SMALL, true, BOARD);
    } else {
        txtDraw(TXT_SMALL, MARGIN, mY, false, "OpenEPaperLink ");
        if (boardBeside())
            txtDraw(TXT_SMALL, MARGIN + txtWidth(TXT_SMALL, "OpenEPaperLink "), mY, true, BOARD);
        mY += txtSlot(TXT_SMALL);
    }
#undef big
}

// the bottom lines: the MAC as the web UI shows it, then the firmware
static const uint8_t __xdata *__xdata mMacIn;
static uint8_t __xdata mLines;
static void footer(void) {
#define mac mMacIn
#define lines mLines
    static uint8_t __xdata i;
    static uint16_t __xdata v;
    if (!lines) return;
    for (i = 0; i < 8; i++) {
        mMac[2 * i] = hexDigit(mac[7 - i] >> 4);
        mMac[2 * i + 1] = hexDigit(mac[7 - i] & 15);
    }
    mMac[16] = 0;
    v = FW_VERSION;
    mFw[0] = 'F'; mFw[1] = 'W'; mFw[2] = ' ';
    for (i = 0; i < 4; i++) mFw[3 + i] = hexDigit((v >> (12 - 4 * i)) & 15);
    mFw[7] = '-'; mFw[8] = 'O'; mFw[9] = 'E'; mFw[10] = 'P'; mFw[11] = 'L'; mFw[12] = '2'; mFw[13] = 0;
    mY = PIC_H - lines * txtSlot(TXT_SMALL);
    line(TXT_SMALL, false, mMac);
    if (lines > 1) line(TXT_SMALL, false, mFw);
#undef mac
#undef lines
}

// mLines = the footer lines that fit below row mLeft (at most two); plain steps, no compiler temporaries
static int16_t __xdata mLeft;
static void footRoom(void) {
    mLeft = PIC_H - mLeft;
    mLines = 0;
    if (mLeft >= txtSlot(TXT_SMALL)) mLines = 1;
    if (mLeft >= 2 * txtSlot(TXT_SMALL)) mLines = 2;
}

void screenCode(const char __xdata *code, const uint8_t __xdata *mac) {
    static uint8_t __xdata i, foot;
    static int16_t __xdata top, need;
    static uint8_t __xdata big;
    for (i = 0; i < 4; i++) {  // "abcd-efgh", "ijkl-mnop"
        mG1[i] = code[i];
        mG1[5 + i] = code[4 + i];
        mG2[i] = code[8 + i];
        mG2[5 + i] = code[12 + i];
    }
    mG1[4] = mG2[4] = '-';
    mG1[9] = mG2[9] = 0;
    need = 2 * txtSlot(TXT_LARGE);
    // the most that fits: the large header and both footer lines, then a small header, then fewer footer lines
    // in small steps: a longer expression needs a compiler temporary in internal RAM, and that is full
    big = 0;
    if (bigHeader()) {
        top = headerRows(2);
        top += need;
        top += 2 * txtSlot(TXT_SMALL);
        if (top <= PIC_H) big = 2;
    }
    if (!big && !boardBeside()) {
        top = headerRows(1);
        top += need;
        top += 2 * txtSlot(TXT_SMALL);
        if (top <= PIC_H) big = 1;
    }
    top = headerRows(big);
    mLeft = top + need;
    footRoom();
    foot = mLines;
    mBig = big;
    header();
    // the code between header and footer, a little above the middle of the space left
    mY = row(top + (PIC_H - foot * txtSlot(TXT_SMALL) - top - need) / 3);
    line(TXT_LARGE, true, mG1);
    line(TXT_LARGE, true, mG2);
    mMacIn = mac;
    mLines = foot;
    footer();
}

void screenPaired(uint8_t channel, const uint8_t __xdata *mac) {
    static char __xdata ch[12];
    static char __xdata *p;
    p = ch;
    *p++ = 'C'; *p++ = 'h'; *p++ = 'a'; *p++ = 'n'; *p++ = 'n'; *p++ = 'e'; *p++ = 'l'; *p++ = ' ';
    if (channel >= 10) *p++ = '0' + channel / 10;
    *p++ = '0' + channel % 10;
    *p = 0;
    mY = row(TOP);
    line(TXT_LARGE, false, "AP Found");
    line(TXT_SMALL, false, "Waiting for data");
    line(TXT_SMALL, true, ch);
#ifndef NO_DIAG
    if (storeName()) line(TXT_SMALL, false, storeNameBuf);  // the tag's own name (spec/06)
#endif
    mMacIn = mac;
    mLeft = mY;
    footRoom();
    footer();
}

#ifndef NO_DIAG
// Diagnostics (command DIAG): a title, then as many of the lines as fit
char __xdata diagText[DIAG_LINES][24];
void screenDiag(void) {
    static uint8_t __xdata i;
    mY = row(TOP);
    if (txtWidth(TXT_LARGE, "Diagnostics") + 2 * MARGIN <= PIC_W) line(TXT_LARGE, false, "Diagnostics");
    else line(TXT_SMALL, false, "Diagnostics");
    for (i = 0; i < DIAG_LINES; i++) {
        if (mY + txtSlot(TXT_SMALL) > PIC_H || !diagText[i][0]) break;
        line(TXT_SMALL, false, diagText[i]);
    }
}

#endif

// power-save: nearly white, the text at another place every day, so nothing burns in
void screenSleeping(uint8_t week) {
    static const uint8_t __code px[8] = {0, 70, 100, 30, 85, 15, 55, 45}, py[8] = {0, 60, 15, 100, 85, 45, 30, 75};
    static int16_t __xdata w, h, x;
    w = PIC_W - 2 * MARGIN - txtWidth(TXT_SMALL, "Sleeping. To continue:");
    h = PIC_H - 2 * TOP - txtSlot(TXT_LARGE) - 2 * txtSlot(TXT_SMALL);
    // 16-bit unsigned (w, h < 400): 32-bit maths would link the long routines, whose arguments need internal RAM
    x = MARGIN + (w > 0 ? (int16_t)((uint16_t)w * px[week & 7] / 100) : 0);
    mY = row(TOP + (h > 0 ? (int16_t)((uint16_t)h * py[week & 7] / 100) : 0));
    if (mY + txtSlot(TXT_LARGE) + 2 * txtSlot(TXT_SMALL) > PIC_H) mY -= 8;
    txtDraw(TXT_LARGE, x, mY, false, "Zz");
    mY += txtSlot(TXT_LARGE);
    txtDraw(TXT_SMALL, x, mY, false, "Sleeping. To continue:");
    mY += txtSlot(TXT_SMALL);
    txtDraw(TXT_SMALL, x, mY, false, "reboot the tag");
}
