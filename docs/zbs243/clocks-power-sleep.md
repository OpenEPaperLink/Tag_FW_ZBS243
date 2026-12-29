# Clocks, power and sleep

## CLKEN (0xB7): one bit per peripheral clock

**[measured]**

| Bit | Gates |
|---|---|
| 0x01 | timer 0/1 |
| 0x02 | event timer (page 0: 0xC1-0xC7, 0xCB, 0xCF, 0xD4-0xD6), see [timers-pwm.md](timers-pwm.md) |
| 0x04 | PWM / timer-2 block (page 0: 0xD8-0xDF, 0xE1-0xEA) |
| 0x08 | SPI (page 4: 0xEC-0xEE) |
| 0x10 | I2C |
| 0x20 | UART |
| 0x40 | nothing found: settable, no visible effect |
| 0x80 | temperature ADC (page 4: 0xE6 0xE7 0xF7 0xFB-0xFE) |

An unclocked peripheral ignores writes and reads 0. The stock SoluM firmware writes CLKEN = 0x2F.

## CLKSPEED (0x8E)

**[measured]**

- Bits 6:4 are the CPU clock divider. 0x01 is full speed (OEPL); 0x11 halves the CPU speed; the stock firmware runs 0x21 (/4) to save power.
- At 0x21 and 0x31 the CPU is too slow for a polled 115200 baud UART.
- Bit 7: no visible effect. `zbs243.h` guesses it selects the oscillator; that has not been confirmed.

## Sleep timer and power registers (XDATA)

These are separate from the event timer.

- **[verified]** 0xDFD9-0xDFDB is a 20-bit countdown that runs while asleep (`RADIO_SleepTimer*`).
- **[verified]** 0xDFF3 holds the sleep timer settings: 0x56 for a 1/32768 s tick, 0x16 for a 1 s tick, |0x80 to start.
- **[verified]** 0xDFF4 is the radio and power control: 0x44 powers down (`sleepForMsec()`). The wake reason is read from 0xDFFB.
- **[verified]** Writing 0xDFF3 or 0xDFF4 can put the chip to sleep, which looks exactly like a hang. Never include them in a blind register sweep.

## RF wake

**[verified]** The chip can wake from sleep on an unmodulated 2.4 GHz carrier. OEPL enables this by clearing bit 2 of 0xDFF4 before sleeping (`RADIO_RadioPowerCtl &= 0xFB` in `powermgt.c doSleep()`); the stock firmware does the same around its sleep.

- **Trigger:** a constant carrier from a few cm away (the OEPL wiki "rf-wake" page uses an nRF24L01 constant carrier, 20 x 10 ms).
- **No false wakes:** ordinary 802.15.4 traffic did not cause a single spurious wake in our tests.
- **Cost in sleep:** about +1.0 µA. A 2.9" tag measured 1.82 µA without RF wake and 2.80 µA with it (PPK2).
- **After waking:** the code continues after the sleep call, the same as a timer wake. The 0xE000-0xE2FF RAM copy happens here too ([memory-map.md](memory-map.md)). The UART is off until the firmware powers it up again; see [firmware-pitfalls.md](firmware-pitfalls.md) for how that turned RF wakes into watchdog resets.

## Low supply voltage

- **[measured]** There is no usable brown-out detector or clean power-on reset: a slowly falling or rising supply can wedge the chip until it gets a proper power cycle.
- **[measured]** Tested on a PPK2 as the only supply, with no debugger attached:
  - A 2.9" SSD tag worked (check-ins, image download, refresh) down to 2.2 V.
  - A 2.7" UC tag's radio stopped at ≤ 2.3 V.
- **[open]** In an earlier bench test the CPU and radio TX kept running at 1.95 V. The flasher was attached then and may have back-fed the tag.

## Sleep and debug ports

A tag on a programmer port without a switchable supply cannot leave the debug state by itself: it needs a real power cycle to run normally after programming.
