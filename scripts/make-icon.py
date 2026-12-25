#!/usr/bin/env python3
"""Draw the app icon: python3 scripts/make-icon.py [preview.png]

Writes the launcher icon into studio-src/packaging/android/apk/res, as vector
drawables for Android 8 and newer and as WebP for older versions. Needs
rsvg-convert (librsvg2-bin) and Pillow. The results are in the repository, so
this only has to run again when the drawing changes.
"""
import io
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw

RES = Path(__file__).resolve().parent.parent / "studio-src/packaging/android/apk/res"

# In Android's units: 108 wide, of which launchers show a shape about 72 wide
NIGHT, DUSK = "#1B2030", "#2E3650"
STROKE = "M31,72 C37,56 46,54 51,62 C56,70 63,71 67,58"
STROKE_WIDTH = 10.5
STROKE_COLORS = [(0, "#2EC4B6"), (0.5, "#FFB238"), (1, "#FF5E5B")]
# A pen that ends where the stroke does, pointing down and to the left
PEN = [
    ("#F4F1EA", "M70.6,49.6 L83.4,27.4 C84.6,25.3 87.2,24.6 89.3,25.8 C91.4,27 92.1,29.6 90.9,31.7 L78.1,53.9 Z"),
    ("#C9CEDB", "M70.6,49.6 L78.1,53.9 L68.4,62.6 C67.6,63.3 66.4,62.6 66.6,61.5 Z"),
    ("#1B2030", "M67.8,56.9 L71.9,59.4 L68.4,62.6 C67.6,63.3 66.4,62.6 66.6,61.5 Z"),
]
# The pen reaches further out than launchers show: bring everything closer to the middle
SCALE, SHIFT_X, SHIFT_Y = 0.78, 6.8, 14.8


def vector(body):
    return f"""<?xml version="1.0" encoding="utf-8"?>
<!-- Made by scripts/make-icon.py -->
<vector xmlns:android="http://schemas.android.com/apk/res/android"
    xmlns:aapt="http://schemas.android.com/aapt"
    android:width="108dp"
    android:height="108dp"
    android:viewportWidth="108"
    android:viewportHeight="108">
{body}</vector>
"""


def gradient(kind, colors, x1, y1, x2, y2):
    items = "".join(f'        <item android:offset="{o}" android:color="{c}"/>\n' for o, c in colors)
    return f"""    <aapt:attr name="android:{kind}">
      <gradient android:type="linear" android:startX="{x1}" android:startY="{y1}" android:endX="{x2}" android:endY="{y2}">
{items}      </gradient>
    </aapt:attr>
"""


def group(body):
    return (f'  <group android:scaleX="{SCALE}" android:scaleY="{SCALE}" android:translateX="{SHIFT_X}" '
            f'android:translateY="{SHIFT_Y}">\n{body}  </group>\n')


def foreground(one_color):
    if one_color:
        stroke = (f'  <path android:pathData="{STROKE}" android:strokeWidth="{STROKE_WIDTH}" android:strokeLineCap="round" '
                  'android:strokeColor="#FFFFFF"/>\n')
        # A gap between stroke and pen, as they have the same color
        pen = f'  <path android:pathData="{PEN[0][1]}" android:fillColor="#FFFFFF"/>\n'
        return vector(group(stroke + pen))
    stroke = (f'  <path android:pathData="{STROKE}" android:strokeWidth="{STROKE_WIDTH}" android:strokeLineCap="round">\n'
              + gradient("strokeColor", STROKE_COLORS, 31, 72, 67, 58) + "  </path>\n")
    return vector(group(stroke + "".join(f'  <path android:pathData="{d}" android:fillColor="{c}"/>\n' for c, d in PEN)))


def background():
    return vector('  <path android:pathData="M0,0h108v108h-108z">\n'
                  + gradient("fillColor", [(0, DUSK), (1, NIGHT)], 20, 10, 88, 98) + "  </path>\n")


def picture(side):
    """The whole icon as an image, without a launcher's shape"""
    stops = "".join(f'<stop offset="{o}" stop-color="{c}"/>' for o, c in STROKE_COLORS)
    pen = "".join(f'<path d="{d}" fill="{c}"/>' for c, d in PEN)
    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 108 108">
<linearGradient id="b" gradientUnits="userSpaceOnUse" x1="20" y1="10" x2="88" y2="98"><stop offset="0" stop-color="{DUSK}"/><stop offset="1" stop-color="{NIGHT}"/></linearGradient>
<linearGradient id="s" gradientUnits="userSpaceOnUse" x1="31" y1="72" x2="67" y2="58">{stops}</linearGradient>
<rect width="108" height="108" fill="url(#b)"/><g transform="translate({SHIFT_X} {SHIFT_Y}) scale({SCALE})">
<path d="{STROKE}" stroke="url(#s)" stroke-width="{STROKE_WIDTH}" stroke-linecap="round" fill="none"/>{pen}</g></svg>"""
    data = subprocess.run(["rsvg-convert", "-w", str(side), "-h", str(side)], input=svg.encode(), stdout=subprocess.PIPE, check=True)
    return Image.open(io.BytesIO(data.stdout)).convert("RGBA")


def shaped(side, radius):
    """What a launcher shows: the middle 72 of 108, cut to a rounded square or a circle"""
    big = side * 4
    full = picture(big * 108 // 72)
    edge = (full.width - big) // 2
    icon = full.crop((edge, edge, edge + big, edge + big))
    mask = Image.new("L", (big, big))
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, big - 1, big - 1), int(big * radius), fill=255)
    icon.putalpha(mask)
    return icon.resize((side, side), Image.LANCZOS)


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


write(RES / "drawable/ic_launcher_studio_background.xml", background())
write(RES / "drawable/ic_launcher_studio_foreground.xml", foreground(False))
write(RES / "drawable/ic_launcher_studio_monochrome.xml", foreground(True))
ADAPTIVE = """<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@drawable/ic_launcher_studio_background" />
    <foreground android:drawable="@drawable/ic_launcher_studio_foreground" />
    <monochrome android:drawable="@drawable/ic_launcher_studio_monochrome" />
</adaptive-icon>
"""
for name, radius in (("ic_launcher_studio", 0.22), ("ic_launcher_studio_round", 0.5)):
    write(RES / f"mipmap-anydpi-v26/{name}.xml", ADAPTIVE)
    for density, side in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
        target = RES / f"mipmap-{density}/{name}.webp"
        target.parent.mkdir(parents=True, exist_ok=True)
        shaped(side, radius).save(target, "WEBP", lossless=True)
if len(sys.argv) > 1:
    sheet = Image.new("RGBA", (900, 420), "#D9DCE3")
    for x, side, radius in ((20, 380, 0.22), (420, 260, 0.5), (700, 96, 0.22), (820, 48, 0.22)):
        icon = shaped(side, radius)
        sheet.alpha_composite(icon, (x, 20))
    sheet.convert("RGB").save(sys.argv[1])
