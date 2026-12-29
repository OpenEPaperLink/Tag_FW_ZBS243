// Which RADIO_curRfState bit tracks the channel being busy? Sample while the C6 floods channel 20 / stays quiet.
#include <stdint.h>
#include "boardcommon.h"
#include "cpu.h"
#include "power.h"
#include "printf.h"
#include "radio.h"
#include "timer.h"
#include "wdt.h"
extern uint8_t __xdata radioChannel;
void main(void) {
    uint16_t n, cnt[8];
    uint8_t b, round = 0, s;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    boardGetOwnMac(mSelfMac);
    radioChannel = 20;
    powerUp(PWR_RADIO);
    radioRxEnable(true, true);
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    pr("\nCCATEST\n");
    while (round < 12) {
        uint32_t t = timerGet();
        for (b = 0; b < 8; b++) cnt[b] = 0;
        n = 0;
        while (timerGet() - t < TIMER_TICKS_PER_SECOND) {
            s = RADIO_curRfState;
            for (b = 0; b < 8; b++)
                if (s & (1 << b)) cnt[b]++;
            n++;
            radioRxFlush();
        }
        pr("r%u n=%u:", round++, n);
        for (b = 0; b < 8; b++) pr(" b%u=%u", b, (uint16_t)((uint32_t)cnt[b] * 100 / n));
        pr("\n");
        wdtPet();
    }
    pr("DONE\n");
    while (1) { wdtPet(); timerDelay(TIMER_TICKS_PER_SECOND); }
}
