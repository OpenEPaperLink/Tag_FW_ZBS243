# SoC drivers (`soc/zbs243/`)

One section per file. Each lists the functions, what they do, and their quirks.

## soc.c / soc.h

| Function | Does |
|---|---|
| `clockingAndIntsInit()` | IEN0 = 0, CLKEN = 0 (every peripheral clock off), CLKSPEED = 0x01 (full speed). Call it first |

`soc.h` also declares functions implemented elsewhere: `rndGen8/32`, `rndSeed`, `rndSeedShiftIn` (in `cpu/8051/random.c`), `selfUpdate()` (in `board/boardcommon.c`) and `TEMP_ISR`. It defines `PDATA` as empty and includes `zbs243.h` and `i2c.h`.

## timer.c / timer.h

Timer 0 in 16-bit mode at 16 MHz / 12 = 1.333 MHz, extended to 32 bits by an overflow counter in the ISR.

| Function | Does |
|---|---|
| `timerInit()` | Clocks the timers (CLKEN |= 0x01), sets timer 0 to 16-bit mode with timer 1 off, starts it and enables its interrupt |
| `timerGet()` | 32-bit tick count. It reads high word, TH0, then TL0 (that order matters: the hardware buffers), and repeats if the high word or TH0 changed meanwhile |
| `timerGetLowBits()` | TL0 alone, for seeding |
| `timerDelay(ticks)` | Busy-waits until more than `ticks` ticks have passed (`<=`, so it waits one tick longer than asked) |
| `T0_ISR` | Interrupt #1: clears TF0, increments the high word |

Constants: `TIMER_TICKS_PER_SECOND` = 1,333,333 and `TIMER_TICKS_PER_MS` = 1333. The 32-bit count wraps every 53.7 minutes, so compare times by subtraction, as `timerDelay()` does.

Quirks:

- **The timer stops during sleep**, and `sleepForMsec()` rewrites it on wake (see below). `timerGet()` measures awake time only.
- Mixing up ticks and milliseconds is easy: `sleepForMsec()` takes ms, while `timerDelay()` and the EPD wait helpers take ticks. Several EPD drivers get this wrong ([board-epd.md](board-epd.md)).

## wdt.c / wdt.h

The watchdog is a 24-bit up-counter at about 62 kHz, reloaded from WDTRSTVAL. It resets the chip on overflow. All registers are on page 4, and every function saves and restores CFGPAGE.

| Function | Does |
|---|---|
| `wdtOn()` / `wdtOff()` | WDTCONF bit 7 and WDTENA |
| `wdtPet()` | WDTPET = 0 (reload) |
| `wdtSetResetVal(val)` | Pets, then loads the low 24 bits of `val`. The timeout is (0x1000000 - val) / 62 kHz |
| `wdtDeviceReset()` | Reload value 0xFFFFFF and enable: the chip resets on the next tick. Never returns |
| `wdt10s()`, `wdt30s()`, `wdt60s()`, `wdt120s()` | Macros: set the reload value for that timeout, then `wdtOn()`. For 10 s the value is 0xFFF68A1F, i.e. 620,001 ticks |

After a watchdog reset, RESET bit 0x01 is set.

## sleep.c / sleep.h

| Function | Does |
|---|---|
| `sleepForMsec(ms)` | Deep sleep with the radio-block sleep timer. Wakes on the timer, on an enabled pin-change interrupt, or (if armed) on RF wake |
| `sleepTillInt()` | Declared, not implemented in the SDK |

What `sleepForMsec()` does, in order:

1. Global interrupts off.
2. Clear `RADIO_IRQ4_pending`, `UNK_C1` bits 0x81 (the event-timer flags) and TF0.
3. On page 4, strobe radio commands 0xCA and 0xC5.
4. Choose the tick:
   - **≤ 32768 ms:** 1/32768 s ticks, count = ms × 32. That is 2.3 % shorter than asked, because 32 ≠ 32.768.
   - **Longer:** 1 s ticks, rounded to the nearest second.
   - **0:** the maximum.
5. Clamp to 20 bits: 0xFFFFF seconds is about 12 days.
6. Load DFD9-DFDB, write the prescaler to DFF3, then set its bit 0x80 (with the NOPs in between, as stock does).
7. Write DFF4 = 0x44: the chip sleeps here, and execution continues after this write on wake.
8. Reset timer 0 to 0xFF00, wait for it to overflow, set TF0 and restore interrupts. The pending timer interrupt then bumps the high word, so `timerGet()` never runs backwards; it jumps forward by up to about 49 ms.
9. Set `UNK_C1` bits 0x81 again.

Quirks:

- **XRAM 0xE000-0xE2FF is overwritten** during the sleep ([memory-map.md](../memory-map.md)).
- **Peripherals are not restored:** no UART, SPI or GPIO state is saved or restored here. The application powers its ports down before and up after. A UART print right after `sleepForMsec()` hangs `uartTx()` ([firmware-pitfalls.md](../firmware-pitfalls.md)).
- **RF wake is armed by the caller**, by clearing DFF4 bit 2 before calling. `sleepForMsec()` then writes 0x44, which keeps bit 2 clear.
- **The wake reason** is in `RADIO_Wake_Reason` (DFFB) afterwards.

## uart.c / uart.h

115200 8N1 on P0.6. The pin function is set by `boardInit()`.

| Function | Tag build | AP build (`AP_FW`) |
|---|---|---|
| `uartInit()` | CLKEN |= 0x20, divisor 0x008A, UARTSTA = 0x12 (sets the TX-empty bit so the first `uartTx()` doesn't wait forever) | Also enables the UART interrupt |
| `uartTx(b)` | Waits for UARTSTA bit 1, clears it, writes UARTBUF. **No timeout** | Queues into a 256-byte ring; starts the transfer if the ring was empty |
| `uartRx()`, `uartBytesAvail()` | not present (TX only) | Read from a 256-byte RX ring |
| `UART_IRQ1` | not present | Interrupt #0: moves bytes between UARTBUF and the rings |

Quirks:

- **[verified]** In the tag build, `uartTx()` hangs if the UART clock is off: after `clockingAndIntsInit()`, or after a sleep before the application powers the UART again. The watchdog resets the tag 10-30 s later.
- The AP build has a "serial bypass": after `>D>` it writes 4100 bytes, XORed with 0xAA, straight into `blockbuffer`. Its trigger (`checkcommand`) is commented out, so it never activates.

## spi.c / spi.h

SPI master, 4 MHz, mode 0. Pins P0.0-P0.2 are set by `boardInit()`. Chip selects are GPIOs owned by the drivers: P1.1 for the external flash, P1.7 for the EPD.

| Function | Does |
|---|---|
| `spiInit()` | CLKEN |= 0x08, SPIENA = 0x81 (page 4) |
| `spiByte(b)` | Full duplex: SPITX = b, SPICFG = 0xA0 (start, 4 MHz, mode 0), wait for bit 0x20 to clear, return SPIRX |
| `spiTXByte(b)` | The same without reading SPIRX |

Each call switches CFGPAGE and back, which costs time per byte. The self-updater inlines the same sequence.

## i2c.c / i2c.h

Interrupt-driven I2C master, 100 kHz, on page 0.

| Function | Does |
|---|---|
| `i2cInit()` | CLKEN |= 0x10; IEN1 |= 4 (interrupt #8); I2CUNKNOWN |= 4; I2CCTL = 0x43 (master), then |= 0x80 (interrupt); I2CSPEED = 0x1A |
| `i2cTransact(trans, n)` | Runs `n` transactions back to back (repeated start between them, stop at the end) and returns an `I2cResult` |
| `I2C_IRQ` | Interrupt #8: the state machine over I2CSTATE |

- A `struct I2cTransaction` is `{deviceAddr (8-bit, R/W bit included), numBytes, bytes}`. `numBytes` counts down while it runs, so after a NAK it tells how far it got.
- The results are I2cOK, I2cWrAddrNAKed, I2cRdAddrNAKed, I2cNonLastDataByteNAKed and I2cInternalError. A NAK on the last written byte is accepted.

Quirks:

- **[code]** `i2cTransact()` waits for the ISR with no timeout. With global interrupts off, an unpowered device holding SDA low, or a state the ISR doesn't expect, it never returns.
- Pins and pull-ups are the caller's job. The SDK doesn't set them.

## flash.c / flash.h

Internal flash: 64 pages of 1 KB, plus the 1 KB infopage at address `FLASH_INFOPAGE_ADDR` = 0x800000.

| Function | Does |
|---|---|
| `flashRead(addr, dst, len)` | Flash to XRAM through the flash DMA |
| `flashWrite(addr, src, len, alsoErase)` | XRAM to flash. With `alsoErase` the whole page is erased first |
| `flashErase(addr)` | Erases the page. There is no erase-only operation, so it does erase + write of one 0xFF byte at offset 0 |

All three:

- check the address: 0x000000-0x00FFFF, or the infopage;
- refuse a length of 0 and any access that crosses a 1 KB page boundary (they return false);
- turn interrupts off, switch the CPU to CLKSPEED 0x21 ("flash ops only work at this speed"), set CFGPAGE 4, program the FWR* registers, trigger with TRIGGER |= 8, busy-wait on TCON2 bit 3, clear TCON2 0x48 and SETTINGS bit 4, then restore everything.

Quirks:

- **The CPU stalls** at a quarter of its speed while the operation runs, with interrupts off. A radio frame arriving meanwhile is lost.
- **Infopage layout** as used by the SDK:
  - 0x0B-0x0E: temperature calibration (see below);
  - 0x10-0x17: the MAC address, least significant byte first (`boardGetOwnMac()`).
- **Page 63** (0xFC00) is where the self-updater copies itself, so application code must stay below it ([board-epd.md](board-epd.md)).

## temperature.c

| Function | Does |
|---|---|
| `adcSampleTemperature()` | Returns °C as an `int8_t` (declared in `adc.h`) |
| `TEMP_ISR` | Interrupt #10: copies TEMPRETH/L and disables its own interrupt (IEN1 bit 4) |

- **Setup:** clock on (CLKEN |= 0x80), then on page 4 TEMPCFG = 0x81, TEMPCAL2 = 0x22, TEMPCAL1 = 0x55, TEMPCAL3/4 = 0, TEMPCAL6 = 3, TEMPCAL5 = 0xFF.
- **Sampling:** each conversion is started by enabling the interrupt, and waited for until the ISR clears it. It takes 9 samples 100 µs apart, drops the first and sums the 10-bit bit-swapped results.
- **Calibration:** 16-bit readings at 30 °C and 45 °C, big-endian, in the infopage at 0x0B-0x0C and 0x0D-0x0E. The average is interpolated against them. Without calibration (0xFFFF) it returns 20 °C, like the stock firmware. Precision is whole degrees; the comment notes that 0.1 °C would be possible.
- **The clock is switched off again** at the end.

The comment block in the file records how TEMPCAL1/2 bits change the reading. [analog.md](../analog.md) has measurements of the same registers.

## radio.c / radio.h, radioCommon.h

IEEE 802.15.4 driver. The interrupt-driven RX goes into 3 buffers; TX is blocking.

`radioCommon.h` is shared across SoC ports:

- channels 11-26 (`RADIO_FIRST_CHANNEL`, `RADIO_NUM_CHANNELS`);
- `RADIO_MAX_PACKET_LEN` 125 (payload without CRC);
- the address and frame-type constants;
- `SHORT_MAC_UNUSED`.

`radio.h` adds `RADIO_PAD_LEN_BY` 2 and `channelList[6]` = {11, 15, 20, 25, 26, 27}.

| Function | Does |
|---|---|
| `radioInit()` | Resets the buffers, then:<br>• `RADIO_unk_F0` |= 0x80;<br>• pulses RESET bit 2 (radio reset);<br>• DFF4 |= 4 (radio power);<br>• sets both DMA channels to the FIFO port 0xDDFA and enables interrupt #5;<br>• strobes 0xC1;<br>• writes the table of calibration values;<br>• strobes 0xC8, 0xC7, 0xC6;<br>• enables the radio interrupts (`RADIO_unk_AF` = 0x70) and interrupt #4 |
| `radioSetChannel(ch)` | Writes the channel, strobes RECEIVE, sets the two per-channel registers from 18-entry tables (channels 11..28). No range check |
| `radioSetTxPower(dBm)` | Clamps to -27..+8, writes (dBm + 30) / 5 → 0..7 |
| `radioRxFilterCfg(mac, shortMac, pan)` | Address filter: PAN, short address (0xFFFF if unused), long address (reversed into DF88) |
| `radioRxEnable(on, autoAck)` | Only sets a flag that the RX ISR checks; the receiver itself keeps running |
| `radioTx(pkt)` | Sends. `pkt[0]` = frame length including the 2 CRC bytes, then the frame without CRC; `pkt[3]` (the sequence number) is remembered for the ACK. Returns false if TX never started, true when the ACK time passed |
| `radioRxAckReset()`, `radioRxAckGetLast()` | Last ACKed sequence number, or -1 |
| `radioRxDequeuePktGet(&buf, &lqi, &rssi)` | Oldest received frame: returns its length without CRC (-1 if none), with RSSI in dBm and LQI |
| `radioRxDequeuedPktRelease()` | Frees that buffer |
| `radioRxFlush()` | Marks all buffers free |
| `RF_IRQ1` | Interrupt #4, on `RADIO_IRQ4_pending`:<br>• 0x40 ACK time;<br>• 0x20 frame in: checks the length, then starts the RX DMA into the next buffer or flushes;<br>• 0x10 preamble: reads `RADIO_currentRSSI` 60 times |
| `RF_IRQ2` | Interrupt #5, on TCON2:<br>• RX DMA done: flushes the FIFO; keeps the frame if its CRC bit (top bit of the last byte) is set, writing RSSI - 56 over the first CRC byte;<br>• TX DMA done;<br>• radio init done (clears SETTINGS bit 4) |

How a frame moves:

- **TX:** the DMA (channel 0) copies length + frame from XRAM into the radio FIFO after the LOAD_TX_FIFO strobe. The radio adds the CRC.
- **RX:** the DMA (channel 1) copies the frame from the FIFO into a buffer. The two CRC bytes arrive replaced by RSSI and a status byte: CRC-OK bit + LQI.

Quirks:

- **[code] No CCA.** The commented-out attempts are still in `radioTx()`.
- **[code] `radioTx()` can hang:** it waits for TX start for up to 65535 polls, but after that it waits for the ACK-time interrupt with no limit.
- **[code] `radioRxFlush()` bug:** it resets the free count but not the read and write indices. If they differ when it's called, the next `radioRxDequeuePktGet()` returns a stale buffer.
- **Auto-ACK can't be turned off:** `radioRxEnable(x, false)` prints "auto ack forced for now" and loops forever.
- **Frames are dropped silently** when all 3 buffers are full, and on a bad length or a bad CRC.
- **[open] TX power mapping:** `radioSetTxPower()` uses -27..+8 dBm, while the header comment says register 0..7 = -5..+8 dBm. Nobody has measured it.
- **Channel 27 isn't 802.15.4:** `channelList` includes it (2485 MHz), outside the standard 11-26.
- **[code] Out-of-range channels:** `radioSetChannel()` indexes its tables with ch - 11, so channels outside 11..28 read past them.
- **RSSI timing:** it is sampled during the preamble (60 reads) and reported with a fixed -56 offset.
