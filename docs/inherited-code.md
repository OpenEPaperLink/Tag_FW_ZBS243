# Code inherited from OpenEPaperLink and the ZBS243 SDK

This document covers what the OEPL2 firmware takes from the ZBS243 SDK (`zbs243_shared/`) and from the OEPL1 firmware this repository used to hold, the bugs found in that code, and where they are fixed. The SDK itself is documented in [zbs243/sdk](zbs243/sdk/).

**The SDK in `zbs243_shared/` is kept as it was.** The OEPL2 firmware compiles fixed copies of the files with bugs (below); the column *SDK still has it* says what `zbs243_shared/` still has, for anyone building other firmware on it.

## What comes from where

| Used how | Files | Notes |
|---|---|---|
| Compiled straight from `zbs243_shared/` (`SDK` in the Makefile) | `soc/zbs243/`: soc, wdt, sleep, spi, timer, flash, temperature; `cpu/8051/`: aes, printf, asmUtil, cpu, random | Unchanged. To change one, copy it into `firmware/sdk/` first |
| Headers from `zbs243_shared/`, and `firmware/include/` (`aes.h`, `settings.h` from the OEPL1 firmware; `oepl-definitions.h` from OpenEPaperLink) | `zbs243.h`, `board/tagtype.h`, the driver headers, `asmUtil.h`, ... | |
| Copied and changed | `firmware/sdk/eeprom.c`, `firmware/sdk/boardcommon.c` | Each starts with a note of what changed |
| | `firmware/epd/ssd-var.c`, `uc-var-27.c`, `uc-var-42.c`, `inc_epd_lowlevel.c` | Changes marked "OEPL2" or "OEPL had ..." in comments |
| | `firmware/radio.c` | The SDK radio driver: 16 buffers, CCA, bounded waits, CPU-RX mode |
| | `firmware/uart_zbs.c` | The SDK UART with a bounded TX wait |
| | `third_party/g5/g5dec.c` | The G5 decoder, smaller arrays plus bounds |
| Not used | SDK `uart.c`, `i2c.c`, `radio.c`; OEPL `drawing.c`, `powermgt.c`, `syncedproto.c`, the UI screens, the 10×16 printer (compiled out with `OEPL2_TEXT`) | OEPL2 has its own NFC I2C, network, power management and text renderer |

## Bugs

| Bug | Upstream file | Effect | Fixed in OEPL2 | SDK still has it |
|---|---|---|---|---|
| `uartTx()` waits for TX-empty without a limit | `soc/zbs243/uart.c` | A print with the UART clock off (e.g. right after a wake) hangs until the watchdog. This made RF wake look like a reboot | `firmware/uart_zbs.c`, fw 0018 | yes |
| EPD sleep timeouts given in timer ticks to `sleepForMsec()`, which takes ms | `board/ssd-var.c`, `uc-var-27.c`, `uc-var-29.c`, `uc-var-42.c` | A panel that never signals ready keeps the tag asleep 18.5-44 h instead of 50-120 s | `firmware/epd/` copies, before fw 001B | yes |
| `radioTx()`: no CCA; unbounded wait for the ACK-time interrupt | `soc/zbs243/radio.c` | Transmits into busy channels; can hang | `firmware/radio.c` | yes |
| `radioRxFlush()` resets the free count but not the read index | `soc/zbs243/radio.c` | A stale frame can be dequeued after a flush | `firmware/radio.c`, fw 001D | yes |
| G5 decoder writes its flip arrays without bounds | the OEPL1 `tag_fw/g5/g5dec.c` | A corrupt stream overruns XRAM. In OEPL2, which shrank the arrays from 640 to 164 entries, any line with more than ~158 colour changes did too (possible on the 2.7" and 4.2") | `third_party/g5/g5dec.c` bounds, fw 001D; identify TLV 0E, and the coordinator sends busier images raw | bounds: yes (its 640-entry arrays cover real images) |
| `loadRawBitmap()` sends one byte too many (`if (!size--) break;`) | `board/uc-var-27.c`, `uc-var-42.c` | Reads past the bitmap and writes one stray byte in the row below each bitmap | `firmware/epd/` copies, fw 001D | yes |
| `clearScreen()` sends height × width / 2 bytes per plane on a 1-bpp panel | `board/uc-var-27.c` | 4× the bytes (with a chip-select toggle each); slow, harmless | `firmware/epd/uc-var-27.c`, fw 001E | yes |
| `selectLUT()`: `malloc(150)` used unchecked | `board/ssd-var.c` | With the heap exhausted, the LUT is read into and written from address 0 | `firmware/epd/ssd-var.c`: `awake.lut`, fw 001E | yes |
| `waveformbuffer` (128 bytes) declared, never used | `board/uc-var-27.c`, `uc-var-42.c` | Wasted XRAM | removed in `firmware/epd/`, fw 001E | yes |
| `eepromInit()`: 320-byte `malloc()` unchecked and leaked on failure paths | `eeprom.c` | OEPL2 calls it on every EEPROM power-up, so a failing chip drained the heap | `firmware/sdk/eeprom.c`: probe once, static 36-byte buffer, fw 001D | yes |
| `eepromPrvBusyWait()` has no timeout | `eeprom.c` | A dead or missing chip hangs every write and erase | `firmware/sdk/eeprom.c`: 4 s, fw 001D | yes |
| W25Q80DV (no SFDP) sized as 512 KB | `eeprom.c` | Half the chip unused | `firmware/sdk/eeprom.c`, fw 001D | yes |
| `selfUpdate()`: `malloc(320)`, no check that the updater fits | `board/boardcommon.c` | | `firmware/sdk/boardcommon.c`: `awake.updater` with a size check, fw 001E | yes |
| `wdtPet()` (writes WDTPET = 0) does not restart the watchdog; only rewriting the reload value (`wdtSetResetVal()`, i.e. `wdt10s()`/`wdt30s()`) does. OEPL itself never calls `wdtPet()` | `soc/zbs243/wdt.c` | A firmware that pets with `wdtPet()` resets after 30 s of awake time summed since boot (the watchdog stops in sleep): OEPL2 up to 0021 rebooted every 5-10 h, sooner with retries or identify rounds, and during firmware transfers | `firmware/power.c` `wdtKick()` (= `wdt30s()`), fw 0021 | yes (the function is there; OEPL does not use it) |
| `selfUpdate()` neither verifies nor survives a power cut | `board/boardcommon.c` | A brown-out during the 63-page copy leaves the tag needing a programmer | Mitigated: OTA refused below 2400 mV (`main.c`, fw 001D). Not verified | yes |

## OEPL2's own bugs found in the same review

| Bug | File | Effect | Fixed |
|---|---|---|---|
| `PLANE_SIZE` computed in 16 bits: 400 × 300 overflows | `firmware/image.c` | On the 4.2" the plane size was 6,808 instead of 15,000 bytes, so every raw image was refused as too large; only G5 worked | fw 001E |
| NFC block write: power cut while the NTAG was still programming | `firmware/nfc.c` | Could wipe block 0, and with it the chip's I2C address (seen on the 88MZ100 port) | fw 001C |
| NFC feature bits set on every board with the NFC footprint | `firmware/ident.c` | Tags without the chip claimed NFC (writing was gated correctly on the caps) | fw 001D |

| Identify: only an ASSOC_ACK echoing the last part's counter was taken. After a lost first part the AP completed its old set with the next round's first part (acknowledged with that part's counter) and began a new set with the resent last part, reported incomplete: the tag identified at every check-in, for as long as the AP kept the set | `firmware/ident.c` | The identify loop (341a on h2, 3e18 on mg21) | fw 0021: any counter of the identify counts, masks add up, only missing parts are resent after an ACK |
| RX queue readers returned without releasing an entry with a length <= 0 | `firmware/net.c` | The drain loops would spin until the watchdog | fw 0021 |
| Tag epoch: no read-back of the boot bit, a failed fold ignored, the 16-bit epoch wrapping to 0, the epoch log reset by a repaired rewrite (counters reused) | `firmware/store.c` | Nonce reuse under the tag key after 65535 boots, a failed flash write, or a power cut during an infopage rewrite | fw 001F (OEPL2_Protocol spec/02 "Tag counters") |

## Looked at, left as they are

- **`sleepForMsec()`'s 32 ticks per ms:** about 2.3 % short on paper. Measured check-ins are 30.8-31.1 s on a 30 s interval, so it doesn't show.
- **`timerDelay()`:** waits one tick (0.75 µs) longer than asked.
- **`i2cTransact()`:** no timeout. Not used: `firmware/nfc.c` has its own I2C with timeouts.
- **`adcSampleTemperature()`:** waits for its interrupt without a timeout. It is only called with interrupts on.
