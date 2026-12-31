// One-shot: write the segmented tag's MAC into infopage 0x10..0x17 (where every other ZBS243 tag has it), by
// programming erased bytes only: no erase, nothing else in the infopage changes. The stock firmware kept the MAC in main
// flash (0x7802..0x7804, 0x7807..0x7809, OEPL's mac_format 2, suffix 0131), which flashing any firmware erases.
// Build: make APP=segmac EXTRA='-DSEG_MAC=0x31,0x01,...' (infopage order: least significant byte first).
#include <stdint.h>

#include "asmUtil.h"
#include "cpu.h"
#include "flash.h"
#include "power.h"
#include "printf.h"
#include "timer.h"
#include "wdt.h"

static const uint8_t __code kMac[8] = {SEG_MAC};
static uint8_t __xdata buf[32];
static uint8_t __xdata mac[8];

static void dump(const char __code *what) {
    uint8_t i;
    flashRead(FLASH_INFOPAGE_ADDR, buf, 32);
    pr("%s:", what);
    for (i = 0; i < 32; i++) pr(" %02x", buf[i]);
    pr("\n");
}

void main(void) {
    uint8_t i, blank = 0xFF, same = 1;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    pr("\nSEGMAC\n");
    dump("before");
    flashRead(FLASH_INFOPAGE_ADDR + 0x10, buf, 8);
    for (i = 0; i < 8; i++) {
        blank &= buf[i];
        if (buf[i] != kMac[i]) same = 0;
        mac[i] = kMac[i];
    }
    if (same) {
        pr("SEGMAC already there\n");
    } else if (blank != 0xFF) {
        pr("SEGMAC REFUSED: 0x10..0x17 not erased\n");
    } else {
        flashWrite(FLASH_INFOPAGE_ADDR + 0x10, mac, 8, false);
        flashRead(FLASH_INFOPAGE_ADDR + 0x10, buf, 8);
        same = 1;
        for (i = 0; i < 8; i++)
            if (buf[i] != kMac[i]) same = 0;
        pr(same ? "SEGMAC WRITTEN\n" : "SEGMAC VERIFY FAILED\n");
    }
    dump("after");
    while (1) {
        wdtPet();
        timerDelay(TIMER_TICKS_PER_SECOND);
        dump("now");
    }
}
