// Segmented tag (SEG_UK): what the other boards get from ui.c, image.c (the drawing) and nfc.c, for a display of 10 digits
// and 14 icons. Content comes in command SEGMENTS (main.c) and lives in RAM only: there is no flash to keep it in,
// and the infopage is not rewritten for content (wear). The panel keeps showing it without power, also across a
// restart; the coordinator sends it again after a boot.
#include "ui.h"

#include <string.h>

#include "image.h"
#include "net.h"
#include "nfc.h"
#include "ota.h"
#include "power.h"
#include "printf.h"
#include "segdisp.h"
#include "store.h"
#include "wdt.h"
#include "flash.h"


// ---- what main.c knows as the image: the content from SEGMENTS
uint32_t __xdata imageId;                // content id on screen (0: none since boot)
uint8_t __xdata segDigits[SEG_DIGITS];   // segments a..g per position
uint16_t __xdata segIcons;
static uint8_t __xdata mShown[12];       // what the panel shows (raw), valid if mShownOk
static bool __xdata mShownOk;

uint8_t __xdata uiEpdFails, uiEpdLastFault;
bool __xdata uiEpdOff, uiPairedPending, uiImagePending, uiOvlNoSig, uiLowBatt;
uint8_t __xdata uiSleepWeek;

// draw segRaw unless it is on the panel already. A failed refresh is tried twice more; three failed sessions in a
// row and the tag stops driving the panel until new content arrives (uiEpdRetry) or a restart
static void drawRaw(void) {
    uint8_t i, f = 0;
    if (mShownOk && !memcmp(mShown, segRaw, 12)) return;
    if (uiEpdOff) return;
    for (i = 0; i < 3; i++) {
        wdtKick();
        f = segDraw(false);
        if (!f) break;
    }
    if (!f) {
        memcpy(mShown, segRaw, 12);
        mShownOk = true;
        uiEpdFails = 0;
        uiEpdLastFault = 0;
        return;
    }
    mShownOk = false;
    uiEpdLastFault = (f & SEGF_RESET ? 0x01 : 0) | (f & SEGF_REFRESH ? 0x08 : 0) | (f & SEGF_WRITE ? 0x01 : 0);
    pr("seg: refresh failed (%02x)\n", f);
    if (++uiEpdFails >= 3) {
        uiEpdOff = true;
        pr("seg: keeps failing, given up\n");
    }
}

static uint8_t __xdata mDg[SEG_DIGITS];
static void text(uint8_t pos, const char __code *s) {
    while (*s && pos < SEG_DIGITS) mDg[pos++] = segChar(*s++);
}
static void showText(void) {  // mDg, no icons
    segCompose(mDg, 0);
    drawRaw();
}

void uiEpdRetry(void) {
    if (uiEpdOff) {
        uiEpdOff = false;
        uiEpdFails = 2;
    }
}

// ---- pairing code: 16 digits on two pages; page n shows digits 8n..8n+7, the large row the first four, the small
// row the next four, and "P1" or "P2" in the two small digits at the bottom
static const char __xdata *mCode;
static uint8_t __xdata mPage;
void uiCodePage(uint8_t page) {
    uint8_t i;
    mPage = page & 1;
    memset(mDg, 0, sizeof(mDg));
    for (i = 0; i < 4; i++) {
        mDg[i] = segChar(mCode[mPage * 8 + i]);
        mDg[6 + i] = segChar(mCode[mPage * 8 + 4 + i]);
    }
    mDg[4] = segChar('P');
    mDg[5] = segChar('1' + mPage);
    showText();
}
uint8_t uiCodePageNow(void) { return mPage; }

void uiShowCode(const char __xdata *code) {
    mCode = code;
    uiCodePage(0);
}

void uiShowPaired(void) {  // "PAIr", the channel in the small digits at the bottom
    uiPairedPending = false;
    memset(mDg, 0, sizeof(mDg));
    text(0, "PAIr");
    mDg[4] = segChar('0' + netChannel / 10);
    mDg[5] = segChar('0' + netChannel % 10);
    showText();
}

void uiShowSleeping(void) {  // power-save (a restart ends it): drawn again every day, against fading
    memset(mDg, 0, sizeof(mDg));
    mShownOk = false;
    text(0, "SLEP");
    showText();
}

void uiShowBlank(void) {  // storage mode: everything white
    memset(mDg, 0, sizeof(mDg));
    mShownOk = false;  // drawn even when it is already blank: a clearing refresh
    showText();
}

void uiShowDiag(void) {}
void uiOverlay(void) {}

// ---- content (command SEGMENTS)
void imageDraw(void) {  // the content again (no icons of the tag's own: every segment belongs to the content)
    if (!imageId) return;
    segCompose(segDigits, segIcons);
    drawRaw();
}
void segShow(void) {  // new content (drawn unless the panel shows exactly these segments already)
    uiEpdRetry();
    uiImagePending = false;
    uiPairedPending = false;
    segCompose(segDigits, segIcons);
    drawRaw();
}
bool segShowOk(void) { return mShownOk; }
void imageInit(void) {}
void imageForget(void) { imageId = 0; }
// pictures and NFC content are refused (image.c takes firmware only); no external flash, no NFC chip
__bit boardGetOwnMac(uint8_t __xdata *mac) { return flashRead(FLASH_INFOPAGE_ADDR + 0x10, mac, 8); }
uint32_t eepromGetSize(void) { return 0; }
uint8_t __xdata nfcAddr, nfcHow;
uint8_t __xdata nfcBlock0[16];
bool __xdata nfcBlock0Ok;
void nfcDetect(void) {}
uint8_t nfcWrite(uint32_t eepromAddr, uint16_t len) {
    (void)eepromAddr;
    (void)len;
    return NFC_NO_CHIP;
}
void writeCharEPD(uint8_t c) { (void)c; }  // printf.c's epdpr() target: no text on this display
