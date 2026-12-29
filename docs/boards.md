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

**Which build is my tag?** A tag running OEPL1 firmware tells the coordinator its type, and the coordinator picks the
build when it moves the tag to OEPL2. With a programmer: the size, and the panel controller (the panel's label, or the
OEPL tag type), decide it. A wrong build shows a garbled or mirrored picture but does no harm; flash the right one.

Other ZBS243 boards (for example the 2.9" UC and the black-and-white variants of OEPL1) aren't built yet: the panel
drivers are in `zbs243_shared/board/`, and a build needs a few lines in the Makefile and `firmware/ident.c`.
