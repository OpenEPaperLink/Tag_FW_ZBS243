// Bench: how long one 1 KB flash page erase + write takes (what the OTA copier does 32 times, segcopy.c), on stage
// page 61 (0xF400). The page is erased again at the end.
#include <stdint.h>
#include "cpu.h"
#include "flash.h"
#include "mem.h"
#include "power.h"
#include "printf.h"
#include "timer.h"
#include "wdt.h"

void main(void) {
    uint32_t t;
    uint16_t i;
    uint8_t k;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    pr("\nPAGETIME\n");
    for (i = 0; i < 1024; i++) ((uint8_t __xdata *)0xE000)[i] = i;
    for (k = 0; k < 5; k++) {
        t = timerGet();
        flashWrite(0xF400, (uint8_t __xdata *)0xE000, 1024, true);
        t = timerGet() - t;
        pr("erase+write 1 KB: %lu us\n", t * 1000UL / TIMER_TICKS_PER_MS);
        t = timerGet();
        flashErase(0xF400);
        t = timerGet() - t;
        pr("erase only: %lu us\n", t * 1000UL / TIMER_TICKS_PER_MS);
        wdtPet();
    }
    pr("DONE\n");
    while (1) { wdtPet(); timerDelay(TIMER_TICKS_PER_SECOND); }
}
