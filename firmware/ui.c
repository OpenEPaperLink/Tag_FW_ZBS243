// Display sessions and the screens the tag draws itself: pairing code, paired, sleeping (text in screens.c, drawn
// with text.c), and the status icons over the stored image.
#include "ui.h"
#include "ui_icons.h"

#include "net.h"
#include "power.h"
#include "printf.h"
#include "screen.h"
#include "screens.h"
#include "store.h"
#include "tagtype.h"
#include "wdt.h"
#include "asmUtil.h"
#include "timer.h"

// ---- display sessions ---------------------------------------------------------------------------------------------
// One session = power up (verified reset), draw, refresh (verified start and end), panel to sleep. A failed attempt
// still sends the panel to deep sleep (blind reset + sleep command), is retried twice, and after EPD_MAX_FAILS failed
// sessions in a row the tag stops driving the panel until a new image arrives or the power is cycled. The whole
// session runs in one 120 s watchdog window, so nothing in it can hang the tag.
#define EPD_MAX_FAILS 3
uint8_t __xdata uiEpdFails, uiEpdLastFault;
bool __xdata uiEpdOff;

static bool begin(void) {
    powerUp(PWR_EPD);
    if (!epdOk) return false;
    selectLUT(EPD_LUT_DEFAULT);
    clearScreen();
    setColorMode(EPD_MODE_NORMAL, EPD_MODE_INVERT);
    return true;
}

static bool end(void) {
    bool ok = drawChecked();
    powerDown(PWR_EPD);
    return ok;
}

bool uiSession(bool (*draw)(void)) {
    uint8_t i;
    if (uiEpdOff) return false;
    wdt120s();
    for (i = 0; i < 3; i++) {
        epdFault = 0;
        if (draw()) {
            uiEpdFails = 0;
            uiEpdLastFault = 0;
            wdt30s();
            return true;
        }
        powerDown(PWR_EPD);  // best effort: leave the panel in deep sleep
        wdtKick();
    }
    wdt30s();
    uiEpdLastFault = epdFault ? epdFault : 0x80;
    if (++uiEpdFails >= EPD_MAX_FAILS) {
        uiEpdOff = true;
        pr("epd: keeps failing, given up\n");
    }
    return false;
}

void uiEpdRetry(void) {  // a new image: allow one more session
    if (uiEpdOff) {
        uiEpdOff = false;
        uiEpdFails = EPD_MAX_FAILS - 1;
    }
}

static const char __xdata *mCode;

static bool codeOnce(void) {
    if (!begin()) return false;
    screenCode(mCode, mSelfMac);
    return end();
}

static bool pairedOnce(void) {
    if (!begin()) return false;
    screenPaired(netChannel, mSelfMac);
    return end();
}

void uiShowCode(const char __xdata *code) {
    mCode = code;
    uiSession(codeOnce);
}

bool __xdata uiPairedPending, uiImagePending;
void uiShowPaired(void) {
    uiPairedPending = false;
    uiSession(pairedOnce);
}

// ---- power-save overlay -------------------------------------------------------------------------------------------
// "no signal" icon (+ battery icon when low) and "Sleeping. Reboot tag to continue", drawn over the stored image (or
// on white). Moved by a few pixels at every daily refresh, in an 8-step pattern, against ghosting.
uint8_t __xdata uiSleepWeek;
bool __xdata uiOvlNoSig, uiLowBatt;  // icons the overlay shows

static void icons(uint8_t dx, uint8_t dy) {
#if SCREEN_WIDTH < SCREEN_HEIGHT
    // landscape picture on a portrait-native panel (2.9", 2.7"): picture top-right is panel (0, 0) (coordinator:
    // buffer (x, y) = picture (w - 1 - y, x)), rotated icons; the battery goes bottom-right of the picture
    if (uiOvlNoSig) loadRawBitmap((uint8_t *)ant, dx, dy, EPD_COLOR_BLACK);
    if (uiOvlNoSig) loadRawBitmap((uint8_t *)cross, 8 + dx, dy, EPD_COLOR_RED);
    if (uiLowBatt) loadRawBitmap((uint8_t *)battery, SCREEN_WIDTH - 16 - dx, dy, EPD_COLOR_BLACK);
#elif SCREEN_WIDTH == 400
    if (uiOvlNoSig) loadRawBitmap((uint8_t *)ant, SCREEN_WIDTH - 24 - dx, 6 + dy, EPD_COLOR_BLACK);
    if (uiOvlNoSig) loadRawBitmap((uint8_t *)cross, SCREEN_WIDTH - 16 - dx, 13 + dy, EPD_COLOR_RED);
    if (uiLowBatt) loadRawBitmap((uint8_t *)battery, SCREEN_WIDTH - 24 - dx, SCREEN_HEIGHT - 16 - dy, EPD_COLOR_BLACK);
#else  // 1.54" and similar: picture = panel, top-right corner
    if (uiOvlNoSig) loadRawBitmap((uint8_t *)ant, SCREEN_WIDTH - 16 - dx, dy, EPD_COLOR_BLACK);
    if (uiOvlNoSig) loadRawBitmap((uint8_t *)cross, SCREEN_WIDTH - 8 - dx, 7 + dy, EPD_COLOR_RED);
    if (uiLowBatt) loadRawBitmap((uint8_t *)battery, SCREEN_WIDTH - 16 - dx, SCREEN_HEIGHT - 10 - dy, EPD_COLOR_BLACK);
#endif
}

// Overlay on a stored image (icons only: no text calls, which on UC drivers switch the panel's scan direction and
// would flip the image)
void uiOverlay(void) { icons((uiSleepWeek & 3) * 2, ((uiSleepWeek >> 2) & 1) * 3); }

// Sleeping screen (on white): the text first, then the icons, so both are written in the same scan direction.
// The text moves to another row at every refresh, against ghosting.
static bool sleepingOnce(void) {  // power-save: white screen, text and icons
    if (!begin()) return false;
    screenSleeping(uiSleepWeek);
    icons((uiSleepWeek & 3) * 2, ((uiSleepWeek >> 2) & 1) * 3);
    return end();
}

void uiShowSleeping(void) { uiSession(sleepingOnce); }

static bool blankOnce(void) {  // storage mode: white on every plane, a full refresh
    if (!begin()) return false;
    return end();
}

void uiShowBlank(void) { uiSession(blankOnce); }

#ifndef NO_DIAG
static bool diagOnce(void) {
    if (!begin()) return false;
    screenDiag();
    return end();
}

void uiShowDiag(void) { uiSession(diagOnce); }
#endif
