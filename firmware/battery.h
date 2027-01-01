#ifndef _BATTERY_H_
#define _BATTERY_H_
#include <stdbool.h>
#include <stdint.h>

// calibration: supply ~= BATT_MV0 + step * BATT_MV_STEP: least-squares fit over two chips (2.7" UC, 2.9" SSD; PPK2
// sweeps 3.0-2.4 V, idle, radio off), +-1 step between chips. Below ~2.3 V the reading stays at its floor (~6).
#define BATT_MV0 2109
#define BATT_MV_STEP 34
#define OTA_MIN_MV 2400        // firmware updates are refused below this (idle reading, radio off)
#define BATT_LOW_MV 2450       // "low battery": flag CI_LOW_BATT and the battery icon
#define BATT_LOW_NIMH_MV 2400  // the same for NiMH cells (battery type 1, spec/06): two give ~2.4-2.5 V most of their
                               // charge. The other two thresholds stay: they are about the chip, flash and display
#define BATT_CRITICAL_MV 2350  // below this (idle): no radio, no flash writes; sleep and measure again

uint16_t battGaugeMv(void);  // ~8 ms; call with the radio off
#endif
