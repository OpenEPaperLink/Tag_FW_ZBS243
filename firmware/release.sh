#!/bin/bash
# Build every board and put the release files in dist/ (CI uploads them as release assets):
#   oepl2-zbs243-<build>-<VERSION>.bin   one per board, <build> as the image marker names it (HW_STRING)
#   manifest.json                        the release manifest (OEPL2_Protocol spec/10-firmware-update.md)
# REQUIRES='{"ap": "030A"}' ./release.sh   adds "requires" to every file (when a release needs newer APs or coordinator)
# The builds carry their release page as identify TLV 09, so any coordinator can find their updates: the repository CI
# runs in (a fork's releases point to the fork), else the official one; OTA_URL=none leaves it out.
# Release builds are QUIET (no UART log: less flash, a little less energy); LOG=1 ./release.sh keeps the log.
# The yellow-accent 4.2" build is left out: its marker is the same as the red one's, so a coordinator couldn't tell
# them apart. Build it by hand (make BUILD=M2_ZBS_42_UCVAR_BWR ACCENT=yellow).
set -e
cd "$(dirname "$0")"
URL=${OTA_URL:-${GITHUB_REPOSITORY:+https://github.com/$GITHUB_REPOSITORY}}
URL=${URL:-https://github.com/OpenEPaperLink/Tag_FW_ZBS243}
[ "$URL" = none ] && URLARG="" || URLARG="OTA_URL=\"$URL\""
echo "OTA URL: ${URLARG:-none}"
unset OTA_URL  # make would take it from the environment, even as "none"
BOARDS="M2_ZBS_16_SSDVAR_152_BWR M2_ZBS_16_SSDVAR2_152_BWR M2_ZBS_22_SSDVAR_BWR M2_ZBS_26_SSDVAR_BWR M2_ZBS_27_UCVAR_BWR M2_ZBS_29_SSDVAR_BWR
        M2_ZBS_42_SSDVAR_BWR M2_ZBS_42_UCVAR_BWR SEG_UK"
rm -rf dist && mkdir -p dist
for b in $BOARDS; do
  mkdir -p build
  make -s BUILD=$b OUT=build/release_$b ${URLARG:+"$URLARG"} $([ -n "$LOG" ] || echo QUIET=1) > build/release_$b.log 2>&1 || { tail -20 build/release_$b.log; echo "$b: build FAILED"; exit 1; }
done
python3 - $BOARDS <<'PY'
import hashlib, json, os, re, sys
files = []
req = json.loads(os.environ["REQUIRES"]) if os.environ.get("REQUIRES") else None
for b in sys.argv[1:]:
    blob = open("build/release_%s/fw.bin" % b, "rb").read()
    m = re.search(rb"OEPL2-FW/([A-Za-z0-9_]+)/0x([0-9A-Fa-f]{4})\0", blob)
    build, ver = m.group(1).decode(), m.group(2).decode().upper()
    name = "oepl2-zbs243-%s-%s.bin" % (build, ver)
    open(os.path.join("dist", name), "wb").write(blob)
    e = {"url": name, "sha256": hashlib.sha256(blob).hexdigest(), "size": len(blob), "kind": "tag", "chip": "zbs243",
         "build": build, "ota_type": "oepl2-zbs243-" + build, "version": ver, "make_build": b}
    if req:
        e["requires"] = req
    files.append(e)
    print("%-48s %6d bytes" % (name, len(blob)))
json.dump({"schema": 1, "files": files, "notes": os.environ.get("RELEASE_NOTES", "")}, open("dist/manifest.json", "w"),
          indent=1)
PY
