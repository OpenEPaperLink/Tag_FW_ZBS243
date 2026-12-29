// SoC battery gauge: the DFE6 comparator (docs/zbs243/analog.md). DFE6 = threshold (0..31) | 0x20 (enable); bit6 reads
// 1 when the supply is below the threshold. Steps are ~36-40 mV; the calibration (two chips) is +-2 steps (~80 mV).
// No display involvement: works the same on every panel type.
#include "battery.h"

#include "timer.h"

static __xdata __at(0xDFE6) volatile uint8_t BATTCMP;

static bool below(uint8_t t) {
    BATTCMP = t | 0x20;
    timerDelay(TIMER_TICKS_PER_SECOND / 2000);  // 0.5 ms settle (the probe scans used this; results were stable)
    return (BATTCMP & 0x40) != 0;
}

// lowest threshold the supply is below: 0..31, 32 = above the range
static uint8_t step(void) {
    uint8_t lo = 0, hi = 32, mid;
    while (lo < hi) {
        mid = (lo + hi) >> 1;
        if (below(mid)) hi = mid;
        else lo = mid + 1;
    }
    return lo;
}

uint16_t battGaugeMv(void) {
    uint8_t saved = BATTCMP & 0x3F, s, m = 0xFF, i;
    for (i = 0; i < 3; i++) {  // minimum of 3: a dip counts, noise at a step edge does not inflate the reading
        s = step();
        if (s < m) m = s;
    }
    BATTCMP = saved;
    return BATT_MV0 + (uint16_t)m * BATT_MV_STEP;
}
