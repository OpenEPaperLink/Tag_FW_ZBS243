# Tag_FW_ZBS243: OEPL2 firmware for ZBS243 tags

Firmware for e-paper price tags with the **ZBS243** (SEM9110) SoC, such as the Solum M2 series, for
[OEPL2](https://github.com/OpenEPaperLink/OEPL2_Protocol): a secure e-paper network where every tag has its own key,
pictures and commands are authenticated, and a tag's radio is on for only a few milliseconds per check-in.

Designed by **Jelmer Bruijn ([jjwbruijn](https://github.com/jjwbruijn))** and **Claude** (Anthropic). Built on
Dmitry Grinberg's ZBS243 work and the OpenEPaperLink tag firmware.

> **Looking for the OpenEPaperLink (OEPL1) firmware?** It is at the tag
> [`oepl1-final`](https://github.com/OpenEPaperLink/Tag_FW_ZBS243/tree/oepl1-final), the last version before this
> repository moved to OEPL2, with its binaries in
> [`binaries/`](https://github.com/OpenEPaperLink/Tag_FW_ZBS243/tree/oepl1-final/binaries).

## What it does

- **Pairing** with a 16-letter code on the screen (16 digits on the segmented tag); a per-tag key, kept through
  reboots and updates.
- **Pictures** as raw 2-bit or G5, authenticated per block, stored in the tag's EEPROM; a redraw with status icons
  (no signal, low battery).
- **Several APs:** scans channels, picks the best AP, moves on when one goes quiet.
- **Firmware updates** over the air, refused on a low battery.
- **Battery** from the SoC's comparator gauge, with a low-battery guard; **NFC** content on boards with an NFC chip;
  **RF wake** for a remote; a MAC override.

All features per firmware version: the [feature table](https://github.com/OpenEPaperLink/OEPL2_Protocol/blob/main/docs/features.md).

## Getting it on a tag

- **A tag that runs OpenEPaperLink firmware:** move it over the air from the OEPL2 coordinator
  ([Moving OEPL1 tags](https://github.com/OpenEPaperLink/OEPL2_Protocol/blob/main/docs/oepl1-migration.md)).
- **With a programmer:** [flasher/](flasher/README.md).
- **Updates:** the coordinator finds new releases here and shows *Update* on each tag.

Then pair it: [Getting started](https://github.com/OpenEPaperLink/OEPL2_Protocol/blob/main/docs/getting-started.md).

## The repository

| path | what |
|---|---|
| [firmware/](firmware/) | the OEPL2 tag firmware |
| [zbs243_shared/](zbs243_shared/) | the ZBS243 SDK (SoC drivers, 8051 support, panel drivers), as the OEPL1 firmware had it |
| [third_party/g5/](third_party/g5/) | the G5 image decoder (Larry Bank, its own license) |
| [flasher/](flasher/) | flashing with a programmer, and clearing a tag's key |
| [docs/](docs/) | [boards](docs/boards.md), [building](docs/building.md), [releases](docs/releases.md), [memory map](docs/memory.md), [inherited code](docs/inherited-code.md), and the [ZBS243 SoC notes](docs/zbs243/README.md) |
| [sdcc/](sdcc/) | scripts to build SDCC from source (the firmware is built with SDCC 4.4.0) |

## Bugs

Open an [issue](https://github.com/OpenEPaperLink/Tag_FW_ZBS243/issues/new/choose). The form asks for the tag's
serial log, the coordinator's debug bundle, the versions and how the tag is powered.

## License

Non-commercial: the firmware builds on Dmitry Grinberg's code, which is free for hobby and other non-commercial use
([LICENSE.txt](LICENSE.txt); for commercial use, contact Dmitry). The G5 decoder has its own license
([third_party/g5](third_party/g5/README.md)). The protocol itself is open ([OEPL2_Protocol](https://github.com/OpenEPaperLink/OEPL2_Protocol)).
See [AUTHORS.md](AUTHORS.md).
