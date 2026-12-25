#!/usr/bin/env python3
"""Like make_pictures.py, for the tools of make_styles.py.

    style_pictures.py thumbs <jobs.json>     one 200x200 picture per tool
    style_pictures.py show <jobs.json>       test strokes for every tool
    style_pictures.py label <painted folder> names next to the painted test strokes
    style_pictures.py adopt <painted folder> put painted thumbnails into thumbs/
"""
import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

import make_styles
from make_pictures import wave, zigzag

COLOURS = {"Printmaking": "#1f2a44", "Hatch, scratch": "#1b1b20", "Ink wash": "#23252b", "Watercolor": "#2d6fb3",
           "Thick paint": "#d4862a", "Effects": "#d9a520"}
SPECIAL = {"Block ink": "#b5342b", "Woodcut ink": "#254b5e", "Riso ink": "#f04e6e", "Grain shader": "#0078bf", "Dot screen": "#e8432e",
           "Line screen": "#00838a", "Granulating": "#4a5a86", "Wet-in-wet": "#b0486f", "Dry watercolor": "#3f7f56", "Water drops": "#7d4fa0",
           "Palette knife": "#c23b2c", "Flat gouache": "#3f8f7f", "Scumble": "#5c7fa8", "Sponge": "#5d7d3c", "Glitter": "#d8649c",
           "Neon tube": "#ff2fa0", "Embroidery": "#b3283c", "Leaves": "#5d9440", "Mosaic": "#2c8f9e", "Spray can": "#e0452a"}
WHITE_ON_BLACK = ("Scratch knife", "Multi-needle")
DARK, PLAIN = "#17181c", "#f6f3ea"


def colour(t):
    return "#ffffff" if t.name in WHITE_ON_BLACK else SPECIAL.get(t.name, COLOURS[t.group])


def ground(t):
    return DARK if t.name in WHITE_ON_BLACK + ("Neon tube",) else PLAIN


def base_ink(points, size=150):
    """Something to carve away"""
    return {"tool": "t1) Block ink", "color": "#1f2a44", "size": size, "points": points}


def thumbs():
    jobs = []
    for t in make_styles.styles():
        size = {"Spider web": 90, "Stippler": 74, "Engraver": 80, "Multi-needle": 50, "Embroidery": 40, "Mosaic": 44, "Leaves": 62, "Glitter": 90, "Metal leaf": 70}.get(t.name, min(t.size, 96))
        strokes = []
        if t.name == "Lino cutter":
            strokes.append(base_ink([[x, 100, 1, 0, 0, 0.3] for x in range(-60, 270, 6)], 240))
        points = []
        for i in range(61):
            k = i / 60
            points.append([18 + 164 * k, 100 - 52 * math.sin(2 * math.pi * k), 0.3 + 0.7 * math.sin(math.pi * min(1, 0.12 + 0.8 * k)), 0, 0, 0.3])
        strokes.append({"tool": t.title, "color": colour(t), "size": size, "points": points})
        jobs.append({"out": t.file + ".png", "w": 200, "h": 200, "bg": ground(t), "strokes": strokes})
    return jobs


SHEETS = [("prints", 0, 9), ("lines", 9, 16), ("ink-water", 16, 26), ("thick-effects", 26, 38)]
ROW, LEFT, WIDTH = 170, 250, 1400


def show():
    """For every tool: light to firm, a filled patch, two strokes that cross, and a quick thin mark"""
    jobs, made = [], make_styles.styles()
    for name, first, last in SHEETS:
        for i, t in enumerate(made[first:last]):
            y, s = ROW // 2, {"tool": t.title, "color": colour(t), "size": min(t.size, 110)}
            strokes = []
            if t.name == "Lino cutter":
                strokes.append(base_ink([[x, y, 1, 0, 0, 0.3] for x in range(-80, WIDTH - LEFT + 80, 8)], 260))
            strokes.append({**s, "points": wave(30, 460, y, 22, lambda k: 0.05 + 0.95 * k, 110)})
            strokes.append({**s, "points": zigzag(560, 740, y - 34, y + 34, 5, lambda k: 0.35 + 0.5 * k)})
            strokes.append({**s, "size": s["size"] * 0.6, "points": wave(840, 990, y, 0, lambda k: 0.8)})
            strokes.append({**s, "size": s["size"] * 0.6, "points": [[915 + 0.01 * k, y - 60 + k * 3, 0.8, 0, 0, 0.3] for k in range(41)]})
            strokes.append({**s, "size": s["size"] * 0.45, "points": wave(1050, 1130, y, 40, lambda k: math.sin(math.pi * k) ** 0.7, 50)})
            jobs.append({"out": f"{name}-{i:02}.png", "w": WIDTH - LEFT, "h": ROW, "bg": ground(t), "strokes": strokes})
    return jobs


def label(path):
    fonts = [ImageFont.truetype("DejaVuSans-Bold.ttf", 20), ImageFont.truetype("DejaVuSans.ttf", 15)]
    made = make_styles.styles()
    for name, first, last in SHEETS:
        sheet = Image.new("RGB", (WIDTH, (ROW + 6) * (last - first)), "white")
        draw = ImageDraw.Draw(sheet)
        for i, t in enumerate(made[first:last]):
            file = os.path.join(path, f"{name}-{i:02}.png")
            if not os.path.exists(file):
                continue
            y = (ROW + 6) * i
            sheet.paste(Image.open(file).convert("RGB"), (LEFT, y))
            draw.text((14, y + 40), t.name, (30, 32, 38), fonts[0])
            lines = [""]
            for word in t.about.split():
                if len(lines[-1]) + len(word) > 25:
                    lines.append("")
                lines[-1] += (" " if lines[-1] else "") + word
            for n, line in enumerate(lines):
                draw.text((14, y + 70 + 20 * n), line, (95, 99, 108), fonts[1])
        sheet.save(os.path.join(path, name + ".jpg"), quality=90)


def main():
    what, path = sys.argv[1:]
    if what == "adopt":
        for t in make_styles.styles():
            Image.open(os.path.join(path, t.file + ".png")).convert("RGB").save(
                os.path.join(make_styles.base.HERE, "thumbs", t.file + ".png"), optimize=True)
    elif what == "label":
        label(path)
    else:
        with open(path, "w") as f:
            json.dump({"thumbs": thumbs, "show": show}[what](), f)


if __name__ == "__main__":
    main()
