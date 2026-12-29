# Flashing ZBS243 tags

A tag gets OEPL2 firmware either **over the air** (a tag that runs OpenEPaperLink firmware: see
[Moving OEPL1 tags](https://github.com/OpenEPaperLink/OEPL2_Protocol/blob/main/docs/oepl1-migration.md); a tag that
already runs OEPL2: the coordinator's *Update* button) or **with a programmer**, described here.

## What you need

- **A flasher:** the OpenEPaperLink [Tag Flasher](https://github.com/OpenEPaperLink/OpenEPaperLink/tree/master/Tag_Flasher)
  (an ESP32-S2 Mini with a cable to the tag's debug pads), or an OEPL AP/Flasher board. Put its firmware on with the
  web installer at https://install.openepaperlink.de.
- **The connection:** VCC, GND, CS, CLK, MISO, MOSI and RESET from the flasher to the tag's debug header (RXD/TXD as
  well for the serial log). The pinout and photos are in the Tag Flasher's README.
- **Python 3** with `pyserial`: `pip install pyserial`.
- **The firmware file for your board:** `oepl2-zbs243-<build>-<version>.bin` from this repository's
  [releases](https://github.com/OpenEPaperLink/Tag_FW_ZBS243/releases) (the builds are listed in
  [docs/boards.md](../docs/boards.md)), or your own build ([docs/building.md](../docs/building.md)).

## Writing the firmware

```sh
python3 OEPL-Flasher.py -p /dev/ttyACM0 -z -e -f write oepl2-zbs243-M2_ZBS_29_SSDVAR_BWR-001E.bin
```

- `-z` a ZBS243 tag, `-e` on the flasher's external port (an AP/Flasher board: `--internalap` or `--altradio` for its
  other ports), `-f` the main flash.
- The infopage (factory calibration, the tag's MAC, and the OEPL2 key) is not touched. A tag that was paired stays
  paired with the same coordinator; a new tag shows its pairing code after the first boot.
- Add `--pt` to the write to see the tag's serial log (115200 baud) afterwards: it helps when something is wrong.

`OEPL-Flasher.py` is the OpenEPaperLink flasher script, copied here unchanged (CC BY-NC-SA 4.0, like OpenEPaperLink;
newer versions are in the Tag Flasher folder linked above).

## Removing a tag's key

A paired tag only answers its own coordinator. Unpair it from there (*Unpair*) whenever you can. If that coordinator is
gone, clear the tag's OEPL2 records with the programmer, keeping its factory data:

```sh
python3 OEPL-Flasher.py -p /dev/ttyACM0 -z -e -i read infopage.bin       # keep this file: it holds the tag's MAC
python3 oepl2_infopage.py show infopage.bin
python3 oepl2_infopage.py clear infopage.bin cleared.bin
python3 OEPL-Flasher.py -p /dev/ttyACM0 -z -e -i write cleared.bin
python3 OEPL-Flasher.py -p /dev/ttyACM0 -z -e -f write oepl2-zbs243-<build>-<version>.bin
```

The last step writes the firmware again, which also erases the flash page the firmware uses to back up the infopage
(a backup left there could put the old key back). The tag then shows a new pairing code.

**Never erase the whole infopage** (`erase -i`): its first 512 bytes hold the factory calibration and the MAC, which
can't be recovered without a dump.
