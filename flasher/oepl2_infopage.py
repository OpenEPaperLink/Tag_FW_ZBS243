#!/usr/bin/env python3
"""Show or clear the OEPL2 records in a ZBS243 infopage dump (1024 bytes, read with OEPL-Flasher.py read -i).

  oepl2_infopage.py show  infopage.bin
  oepl2_infopage.py clear infopage.bin cleared.bin   # forget the key, pairing code and settings (0x200..0x3FF)

The first 0x200 bytes (factory calibration, the MAC at 0x10) are never changed. Write the result back with
OEPL-Flasher.py write -i, together with a firmware write (which erases the flash backup page). See README.md.
"""
import sys

OEPL2_START = 0x200
RECORDS = {0x200: (b"OP2K", "key (paired)"), 0x240: (b"OP2C", "pairing code"), 0x260: (b"OP2S", "settings")}


def show(page):
    print("MAC (factory, infopage 0x10): %s" % page[0x10:0x18][::-1].hex())
    for off, (magic, what) in RECORDS.items():
        print("0x%03X %-14s %s" % (off, what, "present" if page[off:off + 4] == magic else "-"))
    if page[0x260:0x264] == b"OP2S" and page[0x264:0x26C] != b"\xff" * 8:
        print("      MAC override: %s" % page[0x264:0x26C][::-1].hex())


def main():
    if len(sys.argv) < 3 or sys.argv[1] not in ("show", "clear") or (sys.argv[1] == "clear" and len(sys.argv) != 4):
        sys.exit(__doc__)
    page = bytearray(open(sys.argv[2], "rb").read())
    if len(page) != 1024:
        sys.exit("%s: %d bytes; an infopage dump is 1024" % (sys.argv[2], len(page)))
    if page[0x10:0x18] in (b"\xff" * 8, b"\x00" * 8):
        sys.exit("no MAC at 0x10: this doesn't look like a ZBS243 tag's infopage, refusing")
    if sys.argv[1] == "show":
        show(page)
        return
    page[OEPL2_START:] = b"\xff" * (1024 - OEPL2_START)
    open(sys.argv[3], "wb").write(page)
    print("wrote %s: OEPL2 records cleared, factory data kept" % sys.argv[3])


if __name__ == "__main__":
    main()
