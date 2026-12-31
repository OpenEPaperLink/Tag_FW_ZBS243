// Bench test for the segmented display: steps through segment groups, 15 s each, and says which on the UART.
#include <string.h>

#include "asmUtil.h"
#include "cpu.h"
#include "power.h"
#include "printf.h"
#include "segdisp.h"
#include "timer.h"
#include "wdt.h"

static uint8_t __xdata dg[SEG_DIGITS];

static void text(const char __code *s) {
    uint8_t i;
    for (i = 0; i < SEG_DIGITS; i++) dg[i] = *s ? segChar(*s++) : 0;
}

static void show(uint8_t step, bool inv) {
    uint32_t t = timerGet();
    uint8_t f, i;
    f = segDraw(inv);
    pr("STEP %u inv %u fault %02x in %lu ms raw", step, inv, f, (timerGet() - t) / TIMER_TICKS_PER_MS);
    for (i = 0; i < 12; i++) pr(" %02x", segRaw[i]);
    pr("\n");
    for (i = 0; i < 15; i++) {
        wdt30s();
        timerDelay(TIMER_TICKS_PER_SECOND);
    }
}

void main(void) {
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    segPinsSleep();
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    pr("\nSEGTEST\n");
    while (1) {
        memset(segRaw, 0, 12);
        show(0, false);                   // clear
        memset(segRaw, 0xFF, 12);
        show(1, false);                   // everything
        text("0123456789");
        segCompose(dg, 0);
        show(2, false);                   // positions
        text("");
        segCompose(dg, 0x3FFE);
        show(3, false);                   // every icon but the background
        segCompose(dg, 0x0001);
        show(4, false);                   // background only
        memset(segRaw, 0, 12);
        segRaw[5] = 0x01;
        segRaw[10] = 0xE0;
        segRaw[11] = 0xFF;
        show(5, false);                   // the bits nobody named
        text("0123456789");
        segCompose(dg, 0);
        show(6, true);                    // positions, inverted
        memset(segRaw, 0, 12);
        show(7, true);                    // clear, inverted
        text("HELLO 2026");
        segCompose(dg, 0x0001 | (1 << SEGI_STAR));
        show(8, false);
    }
}
