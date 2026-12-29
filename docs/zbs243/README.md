# ZBS243 (SEM9110) SoC notes

Things learned about the ZBS243 by probing real tags: registers beyond `zbs243_shared/soc/zbs243/zbs243.h`, quirks that bite firmware, and dead ends that are worth not repeating. The starting point is Dmitry Grinberg's reverse engineering (register names here are his, as used in `zbs243.h`). These notes only add to it or correct it.

The chip: 8051 core, 64 KB flash, 8 KB XRAM, 16 MHz, 2.4 GHz 802.15.4 radio. Its direct ancestor is the RadioPulse MG2470/MG2475, and a lot of that datasheet carries over, sometimes at other addresses.

## Contents

| Page | What's in it |
|---|---|
| [memory-map.md](memory-map.md) | XDATA map, the two SFR pages (CFGPAGE), RAM lost during sleep, the DMA's view of memory |
| [clocks-power-sleep.md](clocks-power-sleep.md) | CLKEN bit map, CLKSPEED, sleep timer, radio power register, RF wake, sleep currents, low-voltage behaviour |
| [dma.md](dma.md) | The two-channel DMA engine, modes, address map, completion quirk |
| [radio.md](radio.md) | Radio FIFO through SFR 0xFA, command strobes, RNG, stock vs OEPL radio init |
| [timers-pwm.md](timers-pwm.md) | The slow "event" timer (interrupt #6) and the PWM / timer-2 block |
| [analog.md](analog.md) | DFE6 battery gauge (with calibration), temperature ADC |
| [aes.md](aes.md) | The hardware-AES hunt: what the ancestor has, what was tried, current status |
| [firmware-pitfalls.md](firmware-pitfalls.md) | Things that hang, wedge or corrupt a tag, and registers never to write blindly |
| [open-questions.md](open-questions.md) | Known unknowns, with the best lead for each |
| [zbs243_ext.h](zbs243_ext.h) | The findings as C definitions, to include after `zbs243.h` |
| [sdk/](sdk/README.md) | The SDK in `zbs243_shared/`, file by file and function by function: registers, drivers, helpers, board support, and their sharp edges |
| [CHANGELOG.md](CHANGELOG.md) | What was added when |

## How sure is each statement?

Every finding carries one of these tags:

- **[verified]**: reproduced, and used in working firmware.
- **[measured]**: seen in experiments, possibly on one chip only. The text says how many.
- **[inferred]**: follows from the measurements or the MG2470 datasheet, but not tested directly.
- **[open]**: a hypothesis or an unexplained observation.
- **[code]**: read from the source code, not reproduced on hardware (used in the SDK pages).

## Adding a finding

1. Put it on the page for that block; open a new page if no page fits, and add it to the table above.
2. Tag it. Say what was measured, on how many chips, and with what setup (supply, debugger attached or not). A debugger or flasher attached to the tag can back-feed it through its I/O lines, which has misled supply-voltage tests before.
3. If it contradicts an earlier note, correct that note in place and say so in its text. Don't leave two versions.
4. If it is a register fact, update `zbs243_ext.h` too.
5. Add a dated line to `CHANGELOG.md`.

Pull requests with small, single-topic changes are easiest to review.
