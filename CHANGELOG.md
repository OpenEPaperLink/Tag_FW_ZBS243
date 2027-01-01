# Changelog

The OEPL2 tag firmware's versions (`FW_VERSION` in `firmware/net.h`). Each release's notes are its section here.
For OEPL1, see the tag [`oepl1-final`](https://github.com/OpenEPaperLink/Tag_FW_ZBS243/tree/oepl1-final).

## 002E

- **Battery type** (OEPL2_Protocol spec/06, command BATTERY 20): a tag can be told it runs on NiMH cells instead of
  primary cells. It keeps that in its settings (also through an unpair and a new pairing) and reports it in identify
  TLV 19, with its limits per type. For NiMH the low-battery icon comes on below 2400 mV instead of 2450 mV; no
  firmware updates below 2400 mV and the guard below 2350 mV stay as they are, so on two NiMH cells a tag runs close
  to its limits. Storage mode sets it back to primary cells. A coordinator 2.9.0 or later offers it (expert settings).
- **The segmented tag says what it uses** (identify TLV 12 and 1A: asleep 1.5 µA, 313 µC a check-in, 14.6 mC a
  refresh), for the coordinator's battery-life estimate. The other boards send no figures yet (not measured on a
  current build).
- Build: a failed `_Static_assert` stops the build (SDCC reports it only as a warning).

002D was a test build only.

## 002C

- **The segmented tag** (Solum SLT-EM007, UK version, OEPL type F0), build `SEG_UK`: a ZBS243 with a segment display
  (two rows of digits, two small digits, icons, a background that can be black) and no external flash. See
  [docs/boards.md](docs/boards.md#the-segmented-tag). On OEPL2 for the first time:
  - **Pairing** with a 16-digit code (15 random digits and a check digit), shown on two pages that alternate
  - **Content** with the new command SEGMENTS (OEPL2_Protocol spec/06, command 19): digits and icons, white on black
    or black on white; the tag describes its display in identify TLV 17
  - **Keys and settings** in the infopage, through the same store as every other board (with its backup page)
  - **Firmware updates over the air**, received into the second half of the internal flash and checked completely
    (every block, CRC, start vector, build name, battery) before a small copier puts it in place. A power cut during the
    copy restarts it; only the two writes of the first page (about 30 to 130 ms per update) can leave a tag that
    needs a programmer. The tag says how large an image it takes (identify TLV 18, FW_MAX), so a coordinator sends
    nothing bigger. Builds with the UART log are too big for this and take no updates
  - No pictures and no NFC (no flash for them)
- The release set includes `SEG_UK`, so it carries its OTA URL like the other boards


- **The tag's own name** (OEPL2_Protocol spec/06: command 18 NAME, identify TLV 16, feature bit 13): up to 19 plain
  characters (the room left in the settings record), kept on the tag, shown on the "AP Found" screen and second on the
  diagnostics screen. A coordinator (2.5.0 and later) sends its name for the tag and takes the tag's when it has none.
  Kept when the tag is unpaired and across firmware updates, cleared by storage mode, never sent unencrypted. Not in
  the builds with the UART log (no room), like the diagnostics screen
- Fixed: the diagnostics screen's firmware line was not terminated (it showed right only while the memory behind it
  was empty)
- (0029 and 002A were test builds)

## 0028

- **Tags that never woke up again:** after an image or a command the tag checks in again at once. When that check-in
  got no answer (a busy or restarting AP, a transfer cut off) the tag slept for 0 seconds, which the sleep timer takes as
  its longest time, about 49 days: the tag looked dead until its battery was taken out. Seen during transfers and
  firmware updates, in every version up to 0027. Now it tries again after the usual retry time.

## 0027

Versions 0023 to 0026 were test builds only; 0027 has everything since 0022.

- **Release builds have no UART log** (`QUIET=1`): about 6 KB less flash on every board (the 4.2" SSD had 110 bytes
  left), and a little less energy per check-in. A plain `make` still logs; `LOG=1 ./release.sh` builds the release
  set with the log.
- `OTA_URL=none ./release.sh` works (make took the variable from the environment).
- **Diagnostics screen** (command DIAG 15 `[seconds]`, identify feature bit 11): MAC, firmware and last reset, battery
  and temperature, signal both ways, channel and AP, interval; then the picture again. Release builds only (debug
  builds with the log are full on several boards).
- **Long-term sleep:** the "sleeping" screen is redrawn once a day (was once a week).
- The large font has a capital D.

## 0022

- **No more reboots every few hours:** `wdtPet()` (OEPL's SDK) does not restart the ZBS243 watchdog; only reloading it
  does. The watchdog counts awake time only, so a tag reset once its awake time since boot reached 30 s: every 6 to
  10 hours in normal use, or in the middle of a firmware transfer. Now reloaded everywhere (`wdtKick()`).
- **Identify loop fixed:** when a part of the identify packet was lost, the tag could send its identify at every
  check-in for ever. It now accepts the access point's acknowledgement for any part and sends only what is missing.
- **Storage mode** (command STORAGE, feature bit 9; OEPL2_Protocol spec/06): confirm, forget the pairing and the
  stored image, two full refreshes to white, then sleep until the battery is removed.
- **New screens** in the layout of the other OEPL2 firmwares; a paired tag with an image draws it again after the
  first answered check-in at every boot (icons and power-save text from before a restart are gone).
- **2.7" UC:** less pink over white and black, deeper red, sharper lines: the panel's own waveform with VCOM 0.9 V more
  negative and the red voltage 1.2 V lower (docs/uc27-pink.md in the dev tree).
- **1.54" SSDVAR2** (the variant with the picture 8 pixels off) is a release build too.
- NFC boards: the field-detect line is left floating in sleep (no NFC wake: it costs battery on unmodified boards).
- Safer radio queue handling; shorter log lines (the 4.2" SSD build fits again).

## 0020

- **Pairing:** the coordinator learns of a pairing from the tag's first check-in, before the screen refreshes (it used
  to wait for the refresh). The "paired" screen comes after that check-in's answer, or not at all when an image comes
  first; also before a REBOOT or SET_MAC that comes as the first answer (OEPL2_Protocol spec/04 "Paired").
- **No stale screens:** a paired tag without an image shows "paired" after its first answered check-in at every boot
  (a power cut before it was drawn, or a firmware update, left the old screen); back from power-save, the stored image
  replaces "sleeping".
- **Release builds carry their release page** as identify TLV 09, so any coordinator finds their updates.

## 001F

- **Tag counters** (OEPL2_Protocol spec/02): the boot's epoch is read back before it is used, and with none stored
  the tag sends nothing (it tries again every hour). Every infopage rewrite keeps the epoch, also when a power cut
  interrupted it. An epoch that is used up (65535 boots) drops the key and the pairing code, and the tag asks to be
  paired again, instead of wrapping and reusing counters.
- `storetest` checks the repaired rewrite and the used-up epoch.

## 001E

- Transient buffers in awake-only RAM (0xE000-0xE2FF), no malloc heap left.
- 4.2" raw images work (the plane size overflowed 16 bits).
- Fixes from the SDK review: the EPD LUT buffer, the self-updater's buffer and size check, the 2.7" clear screen.

## 001D

- NFC feature bits follow the chip found at boot.
- Fixes from the SDK review: EEPROM probe and timeouts, W25Q80DV size, stale radio frames after a flush, G5 decoder
  bounds (identify TLV 0E tells the coordinator the line limit), one stray byte after each bitmap on UC panels.
- Firmware updates refused below 2400 mV.

## 001C

- A firmware update counts as done only after booting into the new version.
- NFC writes wait until the NTAG finished programming a block.

## 001B and earlier (December 2026)

The first OEPL2 firmware: pairing with the on-screen code, sealed check-ins (CHECKIN 0x57, only what is new),
several APs with scanning and fail-over, image transfer with per-block authentication and BLOCK_WAIT, OTA updates,
the SoC battery gauge and low-battery guard, MAC override, RF wake, NFC scan and write, REDRAW with status icons,
DejaVu Sans text, builds for the 1.54", 2.2", 2.6", 2.7", 2.9" and 4.2" boards.
