// Can a programmed flash byte be programmed again to clear more bits (no erase)? Uses free page 0xF800.
#include <stdint.h>
#include "cpu.h"
#include "flash.h"
#include "power.h"
#include "printf.h"
#include "timer.h"
#include "wdt.h"

void main(void) {
    uint8_t __xdata v, r[4];
    uint8_t i;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    pr("\nFLASHTEST\n");
    flashErase(0xF800);
    flashRead(0xF800, r, 4);
    pr("erased: %02x %02x %02x %02x\n", r[0], r[1], r[2], r[3]);
    v = 0xFF;
    for (i = 0; i < 8; i++) {
        v <<= 1;  // FE, FC, F8 ... 00: one more cleared bit each time
        flashWrite(0xF800, &v, 1, false);
        flashRead(0xF800, r, 2);
        pr("write %02x -> read %02x (next byte %02x)\n", v, r[0], r[1]);
    }
    v = 0xA5;
    flashWrite(0xF801, &v, 1, false);
    v = 0x5A;  // would need 0->1 bits: must NOT read back as 5A
    flashWrite(0xF801, &v, 1, false);
    flashRead(0xF801, r, 1);
    pr("A5 then 5A -> %02x (expect 00)\n", r[0]);
    flashErase(0xF800);
    pr("DONE\n");
    while (1) { wdtPet(); timerDelay(TIMER_TICKS_PER_SECOND); }
}
