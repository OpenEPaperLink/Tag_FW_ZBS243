// Measurement build (make EXTRA=-DEPD_TIMING): logs every BUSY (P2.1) edge after a hardware reset and after a
// controller command, so the reset safeguards can use deadlines that fit the real panels.
#ifdef EPD_TIMING
#include <stdint.h>

#include "asmUtil.h"
#include "power.h"
#include "printf.h"
#include "screen.h"
#include "timer.h"
#include "wdt.h"

void epdWrite(uint8_t reg, uint8_t len, ...);
void configSPI(bool setup);

static uint32_t __xdata mAt[8];
static uint8_t __xdata mLv[8];

static void watch(const char __code *what, uint16_t ms) {
    static uint32_t __xdata t0, now, limit;
    static uint8_t __xdata last, n, i, first;
    limit = (uint32_t)ms * TIMER_TICKS_PER_MS;
    n = 0;
    first = last = P2_1;
    t0 = timerGet();
    while ((now = timerGet()) - t0 < limit) {
        if (P2_1 != last) {
            last ^= 1;
            if (n < 8) {
                mAt[n] = now - t0;
                mLv[n] = last;
                n++;
            }
        }
    }
    pr("epdt: %s: start %u", what, first);
    for (i = 0; i < n; i++) {
        pr(" ->%u", mLv[i]);
        pr("@%luus", mAt[i] * 3 / 4);
    }
    pr(" end %u\n", P2_1);
    wdtKick();
}

void epdTiming(void) {
    uint8_t k;
    configSPI(true);
    epdConfigGPIO(true);
    for (k = 0; k < 3; k++) {
        P2_0 = 1;
        timerDelay(TIMER_TICKS_PER_MS * 10);
        P2_0 = 0;
        timerDelay(TIMER_TICKS_PER_MS * 10);
        P2_0 = 1;
        watch("hw reset", 300);
#if defined(EPD_UCVAR42) || defined(EPD_UCVAR27)
        epdWrite(0x04, 0);  // power on
        watch("power on", 500);
        epdWrite(0x02, 0);  // power off
        watch("power off", 500);
#else
        epdWrite(0x12, 0);  // soft reset
        watch("sw reset", 300);
#endif
    }
    epdEnterSleep();
    epdConfigGPIO(false);
    configSPI(false);
}
#endif
