// Read-only: print the whole 1 KB infopage over the UART (the flasher tools only read its first 256 bytes).
#include <stdint.h>

#include "asmUtil.h"
#include "boardcommon.h"
#include "cpu.h"
#include "flash.h"
#include "power.h"
#include "printf.h"
#include "timer.h"
#include "wdt.h"

static uint8_t __xdata buf[32];

void main(void) {
    uint16_t off;
    uint8_t i, round;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    for (round = 0; round < 3; round++) {
        pr("\nIPDUMP begin\n");
        for (off = 0; off < 0x400; off += 32) {
            flashRead(FLASH_INFOPAGE_ADDR + off, buf, 32);
            pr("%03x:", off);
            for (i = 0; i < 32; i++) pr(" %02x", buf[i]);
            pr("\n");
            wdtPet();
        }
        pr("IPDUMP end\n");
        timerDelay(TIMER_TICKS_PER_SECOND);
    }
    while (1) wdtPet();
}
