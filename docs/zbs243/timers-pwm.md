# Event timer and PWM

Both blocks are on CFGPAGE 0 and clock-gated: they read 0 and ignore writes until their CLKEN bit is set.

## Event timer: a slow periodic timer

The event timer is SFRs 0xC1-0xC3 on page 0. It needs CLKEN 0x02, and it raises interrupt #6 (vector 0x33), enabled with IEN1 bit 0. **[measured]**

- **Start:** C3 = 0x49 (bits 6 and 3 are both required; bit 0 = start; 0x09, 0x41 and 0x01 leave it stopped), then C1 = 0x20 (enable) and C1 = 0x60 (run).
- **Flags:** C1 bits 0x80 and 0x01 are set together each period. Clear them with C1 &= 0x7E, as the stock ISR does. Software can also set them, which pends interrupt #6.
- **Period:** C2 sets the period, on a free-running slow clock (32 kHz class). Roughly 2^(C2/2 - 4) s for even C2:

| C2 | 0 | 2 | 4 | 6 | 8 | A | C | E | F |
|---|---|---|---|---|---|---|---|---|---|
| period (s) | ≤ 0.07 | 0.13 | 0.51 | 0.66 | 1.07 | 2.15 | 4.05 | 7.6 | 7.6 |

  Odd values sit between their neighbours (3: 0.39 s, 5: 0.44 s, 7: 0.57 s, 9: 1.30 s, B: 2.09 s, D: 4.42 s), give or take polling jitter.
- **Stock use:** C2 = 0x0F (about 8 s) with a repeat count of 3..5, as a timeout. It also writes C7/CB (n << 7) and CF, which had no observable effect on the interval.
- **Not a sleep timer:** it runs while awake only. It is not driven by the TEST pin (P1.0) or by the radio. Running it leaves the sleep timer registers (0xDFD9-0xDFDB, 0xDFF3, 0xDFFB) untouched.
- **[inferred]** OEPL's `sleepForMsec()` clears `UNK_C1` bits 0x81 before sleep and sets them after wake. Those are this timer's flag bits.

C helpers (`evtTimerStart()`, `evtTimerPoll()`) are in [zbs243_ext.h](zbs243_ext.h).

## PWM / timer-2 block

The PWM / timer-2 block is on page 0, SFRs 0xD8-0xDF and 0xE1-0xEA. It needs CLKEN 0x04. **[measured]**

- **0xD8, control:** bit 5 or bit 6 = run (two clock or mode selects); bit 7 alone = stopped.
- **0xDF, period:** the counter's top value (0xDF = 0x20 → it counts 0x00..0x1F).
- **0xEA, counter:** fast, counts up or down, wraps.
- **0xD9-0xDE and 0xE1-0xE9:** likely compare/duty and prescaler. Not decoded.
- **[open]** The output pin has not been identified.

Neither the stock firmware nor OEPL uses this block. The MG2470 has a 5-channel PWM, at another address and with another layout.
