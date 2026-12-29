# The ZBS243 SDK (`zbs243_shared/`)

A file-by-file and function-by-function description of the shared code that every ZBS243 tag firmware in this repository builds on. It started as Dmitry Grinberg's ZBS SDK and was extended for OpenEPaperLink. `tag_fw/` uses it through symlinks (`tag_fw/soc`, `tag_fw/cpu`, `tag_fw/board`, `tag_fw/eeprom.c`, ...), so a change here changes the tag firmware.

The hardware behind the registers is described in the [SoC notes](../README.md); these pages describe the code. Statements about what the code does come from reading it. Problems found that way are tagged **[code]**: read from the source, not reproduced on hardware. **[verified]** means the behaviour was also seen on real tags.

## Pages

| Page | Covers |
|---|---|
| [registers.md](registers.md) | Every definition in `soc/zbs243/zbs243.h`, grouped by block, with what is known about each |
| [soc.md](soc.md) | `soc/zbs243/`: clock setup, timer, watchdog, sleep, UART, SPI, I2C, internal flash, temperature sensor, radio |
| [cpu-8051.md](cpu-8051.md) | `cpu/8051/` and `asmUtil.h`: assembly helpers, software AES, random numbers, printf, peephole rules |
| [storage.md](storage.md) | `eeprom.c/.h`: the external SPI flash ("EEPROM") driver and its image header |
| [board-epd.md](board-epd.md) | `board/`: pin setup, the self-updater, the board table, the e-paper drivers, the boot screens; plus `barcode`, `font.h`, `lut.h`, `bitmaps.h` |

## Layout

```
zbs243_shared/
  soc/zbs243/     the chip: registers, peripherals, radio, sleep        -> soc.md, registers.md
  soc/radioCommon.h   radio API shared by SoC ports                      -> soc.md
  cpu/8051/       core-specific helpers, AES, RNG, printf, SDCC flags    -> cpu-8051.md
  asmUtil.h printf.h wdt.h sleep.h adc.h   APIs implemented in cpu/ and soc/
  eeprom.c eeprom.h                       external SPI flash             -> storage.md
  board/          pins, board table, EPD drivers, boot screens           -> board-epd.md
  barcode.c/h font.h lut.h bitmaps.h      drawing assets                 -> board-epd.md
```

## How it is built

The OEPL1 firmware's Makefile (`tag_fw/Makefile`, see the `oepl1-final` tag) pulled the pieces in through `make.mk`
files. The OEPL2 firmware (`firmware/Makefile`) lists the SDK sources it compiles itself, with the same flags:

- `soc/zbs243/make.mk` adds `-DSOC_ZBS243 --model-large` and the sources: soc, wdt, sleep, spi, uart, timer, radio, flash, temperature and i2c, plus `cpu/8051/random.c`, `aes.c` and `printf.c`.
- `cpu/8051/make.mk` adds `-mmcs51 --std-c2x --opt-code-size --peep-file cpu/8051/peep.def --fomit-frame-pointer` and `asmUtil.c`, and selects SDCC.
- `board/make.mk` only holds comments. The code is limited to 0xFC00 bytes, because the last flash page is where the self-updater runs ([board-epd.md](board-epd.md)).
- The application adds `-D<BUILD>` (a board from `board/tagtype.h`), `--xram-loc 0xe300 --xram-size 0x1D00`, and compiles `board/tagtype.c`. That file `#include`s `boardcommon.c` and the right EPD driver `.c` as one translation unit.

`--xram-loc 0xe300` is required: the chip overwrites XRAM 0xE000-0xE2FF during every sleep, so the linker must not place variables there. The region is still usable while awake, for buffers placed there explicitly that are dead by the next sleep (see [memory-map.md](../memory-map.md)).

## Conventions you will meet

- **`#pragma callee_saves f`** tells SDCC that `f` preserves the registers, so callers don't save them. It must match the implementation: the assembly helpers are written for it. Don't add the pragma to C functions that call other code freely.
- **`__reentrant`** puts parameters and locals on the stack instead of in fixed RAM. The large-model default (`--model-large`) puts them in XRAM, where they are not reentrant and cost RAM.
- **`__naked`** functions are pure assembly and depend on SDCC's calling convention for the large model: first argument in DPL/DPH/B/A, the rest on the stack.
- **`__xdata` pointers:** most APIs take `__xdata` (16-bit) pointers. Generic pointers (3 bytes) are slower, and `printf`'s `%s` takes one.
- **CFGPAGE:** every driver that touches a page-4 SFR saves CFGPAGE, sets it, and restores it. Interrupt handlers do the same. New code must too, or it races with the ISRs.

## The SDK is not self-contained

Some shared files depend on the application (the OEPL1 firmware in `tag_fw/` until the `oepl1-final` tag; the OEPL2
firmware provides `aes.h` and `settings.h` in `firmware/include/`):

- `eeprom.c` includes `settings.h`;
- `cpu/8051/aes.c` includes `aes.h`;
- `board/uicommon.c` and the `ui_*.c` screens call `powerUp()`, `powerDown()`, `drawImageFromEeprom()`, `findSlotDataTypeArg()` and use `capabilities`, `curImgSlot` and the `CAPABILITY_*` flags.

A second application that reuses `zbs243_shared/` has to provide these, or leave those files out.

## Sharp edges, in one list

Each one is described on its page.

| Where | What |
|---|---|
| `sleepForMsec()` | 16-bit timer reset and bumped after every sleep; `timerGet()` doesn't count the time asleep ([soc.md](soc.md)) |
| `uartTx()` (tag build) | waits for TX-empty without a limit: hangs if the UART clock is off, e.g. right after a wake **[verified]** |
| `radioTx()` | no CCA; after the TX starts it waits for the ACK-time interrupt without a timeout **[code]** |
| `radioRxFlush()` | resets the free count but not the read/write indices: a stale packet can be returned afterwards **[code]** |
| `radioRxEnable(x, false)` | auto-ACK off is not supported: prints and loops forever |
| `radioSetTxPower()` | maps -27..+8 dBm onto register 0..7; the header says 0..7 = -5..+8 dBm. Which one is right is unmeasured **[open]** |
| `i2cTransact()` | interrupt-driven, waits without a timeout: hangs with interrupts off or a stuck bus **[code]** |
| `flash*()` | switch the CPU to CLKSPEED 0x21 (/4) for the operation, interrupts off; no access may cross a 1 KB page |
| EPD `drawWithSleep()` / `epdBusySleep()` | timeouts given in timer ticks to a function that takes milliseconds: a "50 s" limit is about 18.5 h, "2 s" is 44 min, "120 s" is 44 h **[code]** |
| `epdGetBattery()` | wakes the panel; only resolves 2.15-2.55 V (2600 above that) |
| UC drivers `loadRawBitmap()` | `if (!size--) break;` sends one byte too many: read past the bitmap, written into the row below **[code]** ([board-epd.md](board-epd.md)) |
| `uc-var-27.c` `clearScreen()` | sends height × width / 2 bytes per plane on a 1-bpp panel: 4× the bytes |
| `ssd-var.c` `selectLUT()` | uses its `malloc(150)` without a NULL check |
| `eepromInit()` | leaks its 320-byte buffer on some failure paths; unknown non-SFDP chips are rejected unless `DEBUGEEPROM` **[code]** |
| `eepromPrvBusyWait()` | no timeout **[code]** |
| `selfUpdate()` | no verification and no power-fail safety: a power loss during the 63-page copy leaves the tag unbootable until it is reflashed **[code]** |
