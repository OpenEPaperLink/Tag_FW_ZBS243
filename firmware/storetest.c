// Store test: epoch counting, then a simulated power failure in the middle of an infopage rewrite.
#include <stdint.h>
#include "boardcommon.h"
#include "cpu.h"
#include "flash.h"
#include "power.h"
#include "printf.h"
#include "store.h"
#include "timer.h"
#include "wdt.h"

static void dumpState(void) {
    uint8_t i;
    boardGetOwnMac(mSelfMac);
    pr("mac ");
    for (i = 8; i--;) pr("%02x", mSelfMac[i]);
    pr(", paired %d", storeLoad());
    if (storeLoad()) pr(", epochBase %u, ch %d", keyRec.epochBase, keyRec.channel);
    pr("\n");
}

void main(void) {
    bool repaired;
    setupPortsInitial();
    powerUp(PWR_BASE | PWR_UART);
    timerDelay(TIMER_TICKS_PER_SECOND / 2);
    pr("\nSTORETEST\n");
    repaired = storeCheck();
    pr("storeCheck repaired: %d\n", repaired);
    dumpState();
    pr("epochs: %u %u %u\n", storeBootEpoch(), storeBootEpoch(), storeBootEpoch());
    if (!repaired) {
        pr("simulating power loss during a key rewrite: backup written, infopage erased\n");
        storeLoad();
        storeTestCrash = true;
        storeSaveKey();  // writes the backup, then 'crashes'
        flashErase(FLASH_INFOPAGE_ADDR);  // what a power cut right after the erase leaves behind
        dumpState();
        pr("rebooting\n");
        timerDelay(TIMER_TICKS_PER_SECOND / 10);
        wdtDeviceReset();
    }
    // the epoch near its end: two more epochs, then "used up" (the main firmware then drops the key at its next boot)
    if (storeLoad()) {
        keyRec.epochBase = 0xFFFB;
        storeSaveKey();
        pr("near the end: epochs %u %u, then %u (EPOCH_USED_UP = %u)\n", storeBootEpoch(), storeBootEpoch(),
           storeBootEpoch(), EPOCH_USED_UP);
    }
    pr("DONE\n");
    while (1) { wdtPet(); timerDelay(TIMER_TICKS_PER_SECOND); }
}
