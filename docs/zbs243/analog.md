# Battery gauge and temperature ADC

## Battery gauge: the comparator at 0xDFE6

**[verified]** The stock firmware measures the battery with a comparator, not an ADC. The register is 0xDFE6:

- write `threshold (0..31) | 0x20` (bit 5 = enable);
- wait a moment;
- read bit 6: 1 = the supply is below that threshold.

Bit 6 is read-only, and the writable mask is 0x3F.

### Calibration

Calibration was measured on two chips, with a PPK2 as the only supply and no debugger attached. Each tag was idle with the radio off. The table gives the lowest threshold that reads "below":

| Supply (mV) | 3000 | 2900 | 2800 | 2700 | 2600 | 2500 | 2400 | 2300 | 2200 |
|---|---|---|---|---|---|---|---|---|---|
| 2.7" UC tag | 25 | 22 | 19 | 17 | 14 | 11 | 8 | | |
| 2.9" SSD tag | 27 | 24 | 21 | 19 | 16 | 12 | 9 | 6 | 6 (floor) |

- **Joint fit (3.0-2.4 V):** supply ≈ 2109 + 34 × step mV. The two chips differ by about one step, so expect ±2 steps (±80 mV) without per-chip calibration. The useful range is about 2.1-3.2 V; a fresh CR2450 at 3.0-3.3 V sits at or above the top.
- **Under load the reading drops:** with the radio receiving it fell about 3 steps on one chip and about 11 on the other (internal drop). Right after a transmission it is 4-5 steps below idle; 3 s into an SSD panel refresh it is about the idle value.

### A working algorithm

Use the idle reading with the radio off. Binary-search the threshold 0..31 with a 0.5 ms settle per probe, three times, and take the minimum: a real dip counts, while noise at a step edge doesn't inflate the reading. This takes about 8 ms in total.

**[measured]** The stock firmware does its own version: a 16-iteration tracking loop in five calls, keeping the minimum, with bounds from a calibration byte. It measures during an EPD refresh and after a radio power cycle.

### Pitfall

An earlier bench test, at supplies down to 1.95 V, saw the comparator never trip. That test had the programmer attached, and its 3.3 V I/O lines most likely back-fed the tag. Calibrate with nothing but the supply connected.

### Lineage

The MG2470 has its power-management block at 0x22E0-0x22F2, and its PDMON register (0x22E6) sits at the same offset as 0xDFE6. In the MG2470, bit 6 of that register is the oscillator-OK status. On the ZBS243 the register works as a supply comparator.

### For comparison

On the same tests:

- an SSD panel's own voltage reading gave 2600 down to 2.6 V, then 2450 at 2.5 V, 2250 at 2.4 V and nonsense below that;
- the 2.7" UC panel's low-voltage flag stayed "OK" down to 2.4 V.

The SoC gauge doesn't need the panel awake, and it works the same on every panel type.

## Temperature ADC

The temperature ADC uses SFRs on page 4 and needs CLKEN 0x80. **[measured]**

- **TEMPCFG (0xF7):** bit 0 = start a conversion, bit 3 = done.
- **TEMPCAL2 (0xE7):** bits 5:4 = gain (about ×4 per step), bits 3:1 = a monotonic trim, bit 0 = off.
- **TEMPCAL1 (0xE6):** both nibbles are monotonic trims.
- **0xFB-0xFE:** no effect seen.
- **No input mux found:** it is a temperature sensor only. The MG2470 has a 4-channel sigma-delta ADC with a battery channel (AVDD/3); that mux doesn't seem to exist here.
- **Not usable as a battery gauge:** the raw sum (with TEMPCAL2 = 0x22) stays flat (about 4540) from 3.0 to 2.7 V, then falls (4100 at 2.4 V).
- **Not an ADC:** 0xDFD4-0xDFD7 are static.

`zbs243_shared/adc.h` declares `adcSampleBattery()` with a slope and an intercept, but no implementation exists in this repository's history or in the original SDK. It is an unfinished idea, not a lost driver.
