# Board support, e-paper drivers and screens (`board/`)

## boardcommon.c / boardcommon.h

| Function | Does |
|---|---|
| `boardInit()` | Pin setup (below), then `spiInit()` |
| `powerPortsDownForSleep()` | Every pin to GPIO output, low, no pull-ups, except: P1.1 high (flash deselected), P2.0 high (EPD out of reset), P2.1 input (EPD BUSY) |
| `boardGetOwnMac(mac)` | Reads 8 bytes from infopage 0x10: the MAC, least significant byte first |
| `selfUpdate()` | Installs a firmware image from the external flash (below). Never returns |

### Pins set by `boardInit()`

| Pin | Use |
|---|---|
| P0.0, P0.1 | SPI clock and MOSI (outputs, peripheral function) |
| P0.2 | SPI MISO (input, pull-up) |
| P0.6 | UART TX (peripheral function) |
| P1.1 | External flash chip select (output, idle high) |
| P1.2 | EPD BS1 (output, low) |
| P1.7 | EPD chip select (output, idle high) |
| P2.0 | EPD reset (output) |
| P2.1 | EPD BUSY (input) |
| P2.2 | EPD data/command (output) |

The freezer 2.9" board (`BOARD_QUIRKS_FREEZER_M2_29`) also drives P1.5 low and P1.6 high (flash write protect), and P1.2 high.

### The self-updater

`selfUpdate()` installs a new image from the external flash. Before calling it, the caller must call `eepromReadStart()` at the image's start, leaving chip select asserted.

1. The updater, about 100 bytes of position-independent assembly in `prvUpdateApplierGet()`, is copied into flash page 63 (0xFC00).
2. Interrupts go off and execution jumps there.
3. The updater sets CLKSPEED 0x21 and CFGPAGE 4. Then, for pages 0..62, it reads 1 KB from SPI into XRAM 0xE000-0xE3FF and erase-writes that flash page.
4. It resets the chip through the watchdog.

So an image can be at most 63 pages = 0xFC00 bytes; `board/make.mk` notes this limit. **[code]** Nothing is verified, and a power loss during the copy leaves a partly written flash. The tag then needs a programmer.

## tagtype.h / tagtype.c: the board table

`tagtype.h` selects one board by its build define (`-DM2_ZBS_29_SSDVAR_BWR` etc.) and sets, per board:

- `SCREEN_WIDTH`, `SCREEN_HEIGHT`;
- `HW_TYPE` (the OEPL hardware type) and `HW_STRING`;
- `EEPROM_IMG_EACH` (image slot size);
- `HAS_EEPROM`, `HAS_SCREEN`;
- `NFC_TYPE`;
- the EPD driver (`EPD_SSDVAR`, `EPD_UCVAR27/29/42`);
- the boot UI (`UI_152x152`, `UI_212x104`, `UI_264x176`, `UI_296x128`, `UI_400x300`);
- driver options (`CUSTOMLUTS`, `ALT_DRAW_COMMAND`, `XOFFSET8`, `EPD_BYTEWISE_CS`, `EPD_VAR_FREEZER`).

Shared constants: the settings area is 0x0000-0x0FFF of the external flash, and images start at 0x1000.

| Build | Screen | Driver | UI | Notes |
|---|---|---|---|---|
| M2_ZBS_16_SSDVAR_152_BWR | 152×152 BWR | SSD | 152x152 | |
| M2_ZBS_16_SSDVAR2_152_BWR | 152×152 BWR | SSD | 152x152 | Variant with an 8-pixel offset (`XOFFSET8`, `ALT_DRAW_COMMAND`), HW_SUBTYPE 1 |
| M2_ZBS_16_SSDVAR_200_BW | 200×200 BW | SSD | 152x152 | |
| M2_ZBS_22_SSDVAR_BWR | 104×212 BWR | SSD | 212x104 | |
| M2_ZBS_26_SSDVAR_BWR | 152×296 BWR | SSD | 296x128 | |
| M2_ZBS_27_UCVAR_BWR | 176×264 BWR | UC 2.7 | 264x176 | `EPD_BYTEWISE_CS`: chip select must toggle around every data byte, or the image is garbage |
| M2_ZBS_29_SSDVAR_BWR | 128×296 BWR | SSD | 296x128 | |
| M2_ZBS_29_SSDVAR2_BWR | 128×296 BWR | SSD | 296x128 | |
| M2_ZBS_29_UCVAR_BWR | 128×296 BWR | UC 2.9 (UC8151) | 296x128 | |
| M2_ZBS_29_UCVAR_BW | 128×296 BW | UC 2.9 | 296x128 | No external flash (`HAS_EEPROM` unset) |
| M2_ZBS_29_SSDVAR_BW_FREEZER | 128×296 BW, low temperature | SSD | 296x128 | `EPD_VAR_FREEZER`, freezer pin quirks, `NFC_TYPE` -1 |
| M2_ZBS_42_SSDVAR_BWR | 400×300 BWR | SSD | 400x300 | `NFC_TYPE` 2 |
| M2_ZBS_42_UCVAR_BWR | 400×300 BWR | UC 4.2 | 400x300 | `NFC_TYPE` 2 |

**`NFC_TYPE`** marks the board's NFC footprint: 1 = the I2C NFC chip (the application only probes for it when it is 1), 2 and -1 = other or none. It says nothing about whether this particular tag has the chip fitted. Many don't, so detect the chip at run time.

`tagtype.c` is a single translation unit: it `#include`s `boardcommon.c` and the selected EPD driver `.c`. `uicommon.c` includes the selected `ui_*.c` in the same way.

## inc_epd_lowlevel.c

This file is included into each EPD driver with `EPD_POLARITY_SSD` defined or not. It provides:

- `epdBusyWait(ticks)`: waits until BUSY (P2.1) shows ready (low on SSD, which signals busy with a high level; high on UC), with a timeout **in timer ticks**. Returns false on timeout;
- `epdWaitUntilBusy(ticks)`: the opposite edge;
- `epdWrite(reg, len, ...)`: a command byte plus `len` data bytes, handling data/command and chip select.

## The EPD drivers

There are four drivers with one API (`ssd-var.h`; the UC headers match, and `uc-var-27.h` adds `epdShortInitTest()`):

| Area | Functions |
|---|---|
| Power | `epdConfigGPIO(setup)` (claims or releases the pins), `epdSetup()`, `epdEnterSleep()`, `epdWaitRdy()` |
| Battery | `epdGetBattery()` |
| Waveform | `selectLUT(lut)`: `EPD_LUT_DEFAULT`, `_NO_REPEATS`, `_FAST_NO_REDS`, `_FAST`, `_OTA`. Custom LUT support on the SSD (`customLUT`, `dispLutSize`, `lut.h`) |
| Frame buffer | `beginFullscreenImage()`, `beginWriteFramebuffer(color)`, `endWriteFramebuffer()`, `setWindowX/Y()`, `setPosXY()`, `setColorMode(red, bw)`, `fillWindowWithPattern()`, `clearWindow()`, `clearScreen()`, `loadRawBitmap(bmp, x, y, color)` |
| Refresh | `drawNoWait()`, `drawWithSleep()` |
| Text | `epdPrintBegin(x, y, direction, size, color)`, `epdPrintEnd()`, `writeCharEPD(c)` (used by `epdpr()`), with the built-in 10×16 font, in X or Y direction, single or double size |
| Barcode | `printBarcode(str, x, y)` (Code 128, `barcode.c`) |

Drivers:

- `ssd-var.c`: SSD1619-style controllers, BUSY active high.
- `uc-var-27.c`, `uc-var-29.c`, `uc-var-42.c`: UltraChip variants.
- `sem9010.c`: the segmented tags. It has its own small API (`sem9010_uk.h`): digits, icons, `epdPrint`.

### Bugs in the drivers

- **`loadRawBitmap()`, UC drivers (`uc-var-27.c`, `uc-var-42.c`):** the loop ends with `if (!size--) break;`. It sends `size + 1` bytes: the last one is read past the bitmap and lands in the row below it. `if (!--size) break;` (with an early return for `size == 0`) sends exactly `size`. **[verified]** by fixing it in a firmware that draws all its text this way.
- **`clearScreen()`, `uc-var-27.c`:** sends height × width / 2 bytes per plane. The panel stores 1 bit per pixel (`loadRawBitmap()` sends width / 8 bytes per row), so / 8 is enough. It only writes zeros, so the result is right, but it takes four times as long.
- **`selectLUT()`, `ssd-var.c`:** `malloc(150)` is used without a NULL check. With the heap exhausted, the LUT is read into, and later written from, address 0.
- **`waveformbuffer`, `uc-var-27.c` and `uc-var-42.c`:** declared (128 bytes of XRAM each), never used.

### Waiting in sleep

`drawWithSleep()` and `epdBusySleep()` wait for the end of a refresh in deep sleep. They:

- arm a pin-change wake on BUSY (P2.1: P2INTEN bit 1, P2LVLSEL);
- call `sleepForMsec()`;
- restore the pin configuration.

`epdBusySleep()` also re-enables the watchdog afterwards.

**[code] The timeouts are given in timer ticks** to `sleepForMsec()`, which takes milliseconds:

| Driver | Code | Intended | Actual maximum |
|---|---|---|---|
| ssd-var, uc-var-29 | `sleepForMsec(TIMER_TICKS_PER_SECOND * 50)` | 50 s | 66,666,650 ms ≈ 18.5 h |
| uc-var-27 | `epdBusySleep(2)` → `sleepForMsec(TIMER_TICKS_PER_SECOND * 2)` | 2 s | ≈ 44 min |
| uc-var-27 | `epdBusySleep(120)` | 120 s | ≈ 44 h |
| uc-var-42 | `sleepForMsec(TIMER_TICKS_PER_SECOND * 120)` | 120 s | ≈ 44 h |

Normally the BUSY edge wakes the tag long before that. But a panel that never toggles BUSY (disconnected, dead, or not powered) keeps the tag asleep for most of a day. `epdWaitRdy()`, by contrast, busy-waits with a tick timeout of 50 s, in the right units.

### Battery reading through the panel

`epdGetBattery()` (SSD):

1. resets the panel and turns on its clock and analog block;
2. steps the controller's voltage-detect threshold over 3..7, until the "below threshold" status bit sets;
3. returns 1850 + 100 × step mV, or 2600 if it never sets;
4. sends the panel back to sleep.

So the reading only resolves 2.15-2.55 V, and the panel must be woken for it. The comment says the threshold is "1.9 + val / 10" V, while the code uses 1.85 + val / 10. The `timerDelay(50)` calls in it are 50 ticks (37 µs), not ms. The SoC's own gauge needs no panel ([analog.md](../analog.md)).

## uicommon.c and ui_*.c: boot screens

These files belong to the application but live in `board/`:

| Function | Shows |
|---|---|
| `showSplashScreen()` | Boot screen: version, MAC, capabilities |
| `showAPFound()`, `showNoAP()`, `showLongTermSleep()`, `showNoEEPROM()` | Status screens |
| `showApplyUpdate()`, `showFailedUpdate()` | During OTA |
| `afterFlashScreenSaver()` | After programming |
| `addOverlay()` | Status icons over the current image |
| `displayCustomImage(type)`, `externalWakeHandler(type)` | Draw a `CUSTOM_IMAGE_*` slot (button, NFC, GPIO wake); after 2 s, redraw the previous image |
| `addCapabilities()` | Prints the capability flags on the splash screen |

There is one `ui_<width>x<height>.c` per screen size, chosen by `UI_*` in `tagtype.h`. They call application functions and globals ([README.md](README.md)), and `fwVersion` / `fwVersionSuffix` come from the build's `FW_VERSION`.

## Assets

| File | Content |
|---|---|
| `font.h` | `font[96][20]`: a 10×16 font for ASCII 0x20-0x7F, column-major (from basti79/LCD-fonts) |
| `bitmaps.h` | Small 1-bit icons: debug build, OEPL logo, cloud, receive, failed, antenna, cross, battery. Some have two sizes chosen by screen size |
| `lut.h` | SSD waveform structures (`struct waveform`, `waveform10`) and the LUT group names (`LUTGROUP_*`) used by the LUT tweaks in `ssd-var.c` |
| `barcode.c/.h` | Code 128 generator: zero-init a `struct BarcodeInfo` with the string, then pull bars until `barcodeIsDone()`. `barcodeWidth(n)` gives the width in modules |

The barcode code carries its own licence note: "(c) 2021 Dmitry Grinberg, non-commercial use only, contact licensing@dmitry.gr for other options".
