#!/bin/sh
# Remake the font headers fonts.h uses (needs Pillow and the DejaVu fonts).
cd "$(dirname "$0")"
R=/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf
B=/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf
P=${PYTHON:-python3}
for s in 12 14 15 16 20; do $P mkfont.py dv$s $R $s; done
L=$($P -c 'import mkfont; print(mkfont.LARGE, end="")')
for l in 22 28 30 32 40; do $P mkfont.py dvb$l $B $l --chars "$L"; done
