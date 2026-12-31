# Boards

One firmware build per board type (`BUILD=` in the Makefile, the build name in identify TLV 08 and in the release
file names).

| build | tag | panel | resolution | colours | tested |
|---|---|---|---|---|---|
| `M2_ZBS_16_SSDVAR_152_BWR` | 1.54" | SSD1619 | 152 × 152 | black, white, red | yes |
| `M2_ZBS_22_SSDVAR_BWR` | 2.2" | SSD | 212 × 104 | black, white, red | yes |
| `M2_ZBS_26_SSDVAR_BWR` | 2.6" | SSD | 296 × 152 | black, white, red | yes |
| `M2_ZBS_27_UCVAR_BWR` | 2.7" | UC | 264 × 176 | black, white, red | yes |
| `M2_ZBS_29_SSDVAR_BWR` | 2.9" | SSD1619 | 296 × 128 | black, white, red | yes |
| `M2_ZBS_42_SSDVAR_BWR` | 4.2" | SSD1619 | 400 × 300 | black, white, red | yes |
| `M2_ZBS_42_UCVAR_BWR` | 4.2" | UC | 400 × 300 | black, white, red | yes |
| `M2_ZBS_42_UCVAR_BWR` with `ACCENT=yellow` | 4.2" | UC | 400 × 300 | black, white, yellow | builds |
| `SEG_UK` | segmented SLT-EM007 (UK) | SEM9010 segment display | 10 digits, 14 icons | black, white | yes (3 tags) |

**Which build is my tag?** A tag running OEPL1 firmware tells the coordinator its type, and the coordinator picks the
build when it moves the tag to OEPL2. With a programmer: the size, and the panel controller (the panel's label, or the
OEPL tag type), decide it. A wrong build shows a garbled or mirrored picture but does no harm; flash the right one.

Other ZBS243 boards (for example the 2.9" UC and the black-and-white variants of OEPL1) aren't built yet: the panel
drivers are in `zbs243_shared/board/`, and a build needs a few lines in the Makefile and `firmware/ident.c`.

## The segmented tag

The Solum SLT-EM007, UK version (a "£" in front of the rows), OEPL tag type F0: a ZBS243 with a segment display and
**no external flash**. Its display has a large row `£ 1 88.88 p`, a small row of the same shape, two small digits, five
icons (diamond, arrow, star, circle, square) and a background that can be switched black; a refresh takes 0.8 s. The
segment map comes from the OEPL1 "Tag AP" code (`zbs243_shared/board/sem9010*.{c,h}`). The EU version (a "€") has a
different map and isn't built.

- **MAC:** the stock firmware keeps it in main flash (at 0x7802, OEPL's MAC format 2), not in the infopage. The OEPL
  flasher copies it into the infopage (0x10) when it flashes the tag, before it erases the main flash, so OEPL2 finds
  it there like on every other ZBS243 tag. Check it against the label afterwards.
- **Keys and settings** live in the infopage and its backup page (0xF800) through `firmware/store.c`; a firmware
  update doesn't touch them.
- **Pairing code:** 16 digits, shown as two pages (`P1`, `P2`) that alternate. Guessing a code from a recorded join
  takes one GPU about two years (15 random digits, 1024 key-derivation rounds), against about 10^6 years for the
  16-letter codes of the other tags; the prize is this one tag's key.
- **Firmware updates:** pages 0 to 30 hold the running image, 31 to 61 the received one, 62 is the store's backup page
  and 63 the copier: an image is at most 31,744 bytes (the build refuses a bigger one). Builds with the UART log are
  bigger and take no updates.
- **Measured** (release build, 3.0 V): 1.5 µA asleep, 42 ms and about 310 µC per check-in, about 15 mC for a check-in
  with new content (the refresh).

