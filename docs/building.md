# Building

## Requirements

- **SDCC 4.4.0** (other versions may make larger code; the firmware is close to its 62 KB limit). Get the
  [release](https://sourceforge.net/projects/sdcc/files/) for your system, or build it with the scripts in
  [sdcc/](../sdcc/) (they build 4.2.0 by default: set the version there).
- `make` and `objcopy` (binutils).

## Building

```sh
cd firmware
make BUILD=M2_ZBS_29_SSDVAR_BWR          # one board: build/main_<BUILD>/fw.bin
make BUILD=M2_ZBS_42_UCVAR_BWR ACCENT=yellow
./release.sh                             # all boards: dist/ with the release files and manifest.json
```

The boards are listed in [boards.md](boards.md). A build fails if the image would reach 0xF800 (the page the firmware
uses to back up the infopage, [memory.md](memory.md)).

## Options

| make variable | |
|---|---|
| `BUILD` | the board (required) |
| `ACCENT=yellow` | the 4.2" UC with yellow instead of red |
| `QUIET=1` | no UART log: about 6 KB less flash and a little less energy per check-in. `release.sh` builds the release files this way (`LOG=1 ./release.sh` keeps the log); a plain `make` keeps it, for debugging |
| `OTA_URL='"https://…"'` | identify TLV 09: where a coordinator should look for this build's updates. `release.sh` sets it to the repository's release page (on GitHub Actions the repository it runs in, so a fork's releases point to the fork; `OTA_URL=none ./release.sh` leaves it out) |
| `EXTRA=-DFW_VERSION=0x0012` | another version number, to test updates |
| `ORIG_EPD=1` | the SDK's original panel driver instead of the fixed copy (for comparisons) |
| `APP=<name>` | a test program instead of the firmware: `bringup`, `flashtest`, `storetest`, `ipdump`, `ccatest` (see each file's first lines) |

## Layout

`firmware/` holds the OEPL2 code; it compiles a few unchanged files from `zbs243_shared/` (SoC and 8051 support) and
its own fixed copies of others (`firmware/sdk/`, `firmware/epd/`, `firmware/radio.c`, `firmware/uart_zbs.c`):
[inherited-code.md](inherited-code.md).
