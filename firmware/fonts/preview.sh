#!/bin/sh
# Preview the tag's text screens for every board on a PC: fonts/preview/<board>-<screen>.png and sheet.png
cd "$(dirname "$0")"
mkdir -p preview
for b in 152x152 212x104 296x128 296x152 264x176 400x300; do
    W=${b%x*}; H=${b#*x}
    # the panel buffer: portrait-native boards are SCREEN_WIDTH = the short side
    case $b in 212x104) SW=104; SH=212;; 296x128) SW=128; SH=296;; 296x152) SW=152; SH=296;; 264x176) SW=176; SH=264;; *) SW=$W; SH=$H;; esac
    gcc -O1 -o preview/p_$b -DSCREEN_WIDTH=$SW -DSCREEN_HEIGHT=$SH -D__code= -D__xdata= -D__reentrant= -DTXT_HOST \
        -Ihost -I.. host/preview.c ../text.c ../screens.c || exit 1
    (cd preview && ./p_$b >/dev/null && for s in code paired sleep0 sleep4; do mv $s.ppm $b-$s.ppm; done)
done
${PYTHON:-python3} - <<'PY'
from PIL import Image, ImageDraw, ImageFont
import glob, os
boards = ["152x152", "212x104", "296x128", "296x152", "264x176", "400x300"]
shots = ["code", "paired", "sleep0", "sleep4"]
S = 2
ims = {(b, s): Image.open("preview/%s-%s.ppm" % (b, s)) for b in boards for s in shots}
for k, im in ims.items(): im.save("preview/%s-%s.png" % k); os.remove("preview/%s-%s.ppm" % k)
rowh = [max(ims[(b, s)].height for s in shots) * S + 34 for b in boards]
W = sum(max(ims[(b, s)].width for b in boards) * S + 16 for s in shots) + 16
sheet = Image.new("RGB", (W, sum(rowh) + 10), (60, 60, 70)); d = ImageDraw.Draw(sheet)
lab = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 18)
y = 6
for b, rh in zip(boards, rowh):
    x = 16
    d.text((16, y), b, font=lab, fill=(230, 230, 230))
    for s in shots:
        im = ims[(b, s)].resize((ims[(b, s)].width * S, ims[(b, s)].height * S), Image.NEAREST)
        sheet.paste(im, (x, y + 26)); d.rectangle([x - 1, y + 25, x + im.width, y + 26 + im.height], outline=(150, 150, 150))
        x += max(ims[(bb, s)].width for bb in boards) * S + 16
    y += rh
sheet.save("preview/sheet.png"); print("preview/sheet.png", sheet.size)
PY
