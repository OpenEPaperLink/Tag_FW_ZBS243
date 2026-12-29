# Changelog

The OEPL2 tag firmware's versions (`FW_VERSION` in `firmware/net.h`). Each release's notes are its section here.
For OEPL1, see the tag [`oepl1-final`](https://github.com/OpenEPaperLink/Tag_FW_ZBS243/tree/oepl1-final).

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
