#!/usr/bin/env python3
"""Describe pictures for the self test's `draw` mode, which paints them with
the real brush engine (see tests/selftest/README.md).

    make_pictures.py thumbs <jobs.json>     one 200x200 picture per tool
    make_pictures.py show <jobs.json>       test strokes for every tool
    make_pictures.py label <painted folder> names next to the painted test strokes
    make_pictures.py adopt <painted folder> put painted thumbnails into thumbs/
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import make_tools

COLOURS = {"Paint markers": "#f2542d", "Ink markers": "#3a86c8", "Pens": "#1d2433", "Pencils": "#34363c",
           "Crayon, pastel": "#b5432f", "Pencil helpers": "#ffffff"}
SPECIAL = {"Highlighter": "#ffe600", "Colored pencil": "#2f6db5", "Charcoal stick": "#222222", "Soft pastel": "#5b7f9e",
           "Ballpoint": "#1c3f9c", "Oil pastel": "#d9822b", "Felt-tip pen": "#1f6f5c", "Fine paint marker": "#0e8f86",
           "Chisel paint marker": "#f0b400", "Broad paint marker": "#2a6fdb", "Brush paint marker": "#d63a7a",
           "Dry paint marker": "#6a4fc0", "Wet paint marker": "#f4c430", "Chisel marker": "#5aa469"}


def colour(tool):
    return SPECIAL.get(tool.name, COLOURS[tool.group])


def wave(x1, x2, y, height, pressure, steps=60, tilt=0, speed=0.3, turns=1.0):
    """A stroke like an S on its side. pressure: function of 0..1"""
    points = []
    for i in range(steps + 1):
        t = i / steps
        points.append([x1 + (x2 - x1) * t, y - height * math.sin(2 * math.pi * turns * t), round(pressure(t), 4), tilt, 0,
                       speed(t) if callable(speed) else speed])
    return points


def zigzag(x1, x2, y1, y2, rows, pressure, tilt=0):
    points = []
    for i in range(rows * 24 + 1):
        t = i / (rows * 24)
        across = abs((t * rows) % 2 - 1)
        points.append([x1 + (x2 - x1) * across, y1 + (y2 - y1) * t, round(pressure(t), 4), tilt, 0, 0.3])
    return points


def hook(pressure, steps=70, tilt=0):
    """The stroke in a thumbnail: comes in from the right, turns and ends under the tip of the tool"""
    p = [(196, 150), (125, 205), (-45, 190), (TIP[0], TIP[1])]
    points = []
    for i in range(steps + 1):
        t = i / steps
        w = [(1 - t) ** 3, 3 * t * (1 - t) ** 2, 3 * t * t * (1 - t), t ** 3]
        points.append([sum(k * q[0] for k, q in zip(w, p)), sum(k * q[1] for k, q in zip(w, p)), round(pressure(t), 4), tilt, 0, 0.3])
    return points


TIP = (78, 116)


def thumbs():
    jobs = []
    for t in make_tools.tools():
        strokes, c = [], colour(t)
        size = {"Broad paint marker": 22, "Chisel paint marker": 52, "Highlighter": 46, "Shading pencil": 95,
                "Soft pastel": 62, "Charcoal stick": 66, "Chisel marker": 52}.get(t.name, min(t.size, 90))
        if t.group == "Pencil helpers":
            strokes.append({"tool": "q4) 6B pencil", "color": "#2a2c31", "size": 90, "points": zigzag(0, 200, 108, 200, 16, lambda _: 0.75, 58)})
        elif t.name == "Wet paint marker":
            strokes.append({"tool": "m3) Chisel paint marker", "color": "#2a6fdb", "size": 90,
                            "points": [[60, y, 1, 0, 0, 0.3] for y in range(110, 230, 5)]})
        firm = t.name in ("Dry paint marker", "Wax crayon", "HB pencil", "Mechanical pencil", "Ballpoint")
        strokes.append({"tool": t.title, "color": "#ffffff" if t.name == "Gel pen" else c, "size": size,
                        "points": hook((lambda x: 0.8) if firm else (lambda x: 0.25 + 0.7 * math.sin(math.pi * min(1, 0.1 + x)) ** 1.1),
                                       tilt=56 if t.group == "Pencils" and t.name not in ("Mechanical pencil", "HB pencil") else 0)})
        jobs.append({"out": t.file + ".png", "w": 200, "h": 200, "bg": "#2c3550" if t.name == "Gel pen" else "#d6d6d6", "strokes": strokes})
    return jobs


# The little drawings of the tools: a row of round pieces along an axis, from
# the tip (0) outwards, each (length, half width at start, at end, colour, gloss)

WOOD, STEEL, WHITE, DARK, PAPER = (226, 188, 138), (176, 184, 194), (240, 240, 238), (52, 55, 62), (205, 200, 190)


def rgb(text):
    return tuple(int(text[i:i + 2], 16) for i in (1, 3, 5))


def pieces(t):
    c, n = rgb(colour(t)), t.name
    if t.group == "Paint markers":
        tip = {"Fine paint marker": [(9, 1.5, 2.5, c, 0), (14, 5, 8, WHITE, 1)], "Medium paint marker": [(14, 3, 8, c, 0), (10, 11, 13, WHITE, 1)],
               "Chisel paint marker": [(15, 11, 12, c, 0), (10, 14, 15, WHITE, 1)], "Broad paint marker": [(17, 19, 19, c, 0), (9, 21, 21, WHITE, 1)],
               "Brush paint marker": [(26, 0.5, 8, c, 0), (9, 10, 12, WHITE, 1)], "Dry paint marker": [(16, 7, 10, PAPER, 0), (10, 12, 14, WHITE, 1)],
               "Wet paint marker": [(16, 6, 10, c, 0), (10, 12, 14, WHITE, 1)]}[n]
        w = 21 if n == "Broad paint marker" else 17
        return tip + [(9, w - 2, w, WHITE, 1), (34, w, w, c, 1), (120, w, w, WHITE, 1)]
    if n == "Brush marker":
        return [(24, 0.5, 6, c, 0), (12, 8, 13, DARK, 1), (30, 15, 15, WHITE, 1), (10, 15, 15, c, 1), (120, 15, 15, WHITE, 1)]
    if n == "Chisel marker":
        return [(14, 9, 10, c, 0), (12, 12, 15, DARK, 1), (30, 16, 16, WHITE, 1), (10, 16, 16, c, 1), (120, 16, 16, WHITE, 1)]
    if n == "Highlighter":
        return [(13, 8, 9, (240, 214, 0), 0), (14, 11, 17, DARK, 1), (140, 18, 18, c, 1)]
    if n == "Felt-tip pen":
        return [(10, 2.5, 4, c, 0), (16, 6, 11, c, 1), (140, 12, 12, c, 1)]
    if t.group == "Pens":
        body = {"Technical pen": DARK, "Fineliner": (200, 196, 180), "Ballpoint": (28, 63, 156), "Gel pen": (225, 232, 240),
                "Fountain pen": (92, 28, 40), "Dip pen": (120, 74, 40), "Brush pen": (30, 30, 34), "Calligraphy pen": (24, 74, 70)}[n]
        front = {"Technical pen": [(11, 1, 1.2, STEEL, 1), (12, 4, 6, STEEL, 1)], "Fineliner": [(8, 1.2, 1.5, DARK, 0), (12, 4, 7, STEEL, 1)],
                 "Ballpoint": [(24, 1, 8, (222, 176, 80), 1)], "Gel pen": [(20, 1, 7, STEEL, 1), (14, 8, 11, (150, 160, 175), 1)],
                 "Fountain pen": [(27, 0.6, 8, (226, 186, 92), 1), (14, 8, 9, DARK, 1)], "Dip pen": [(32, 0.4, 7, STEEL, 1), (10, 7, 7, DARK, 1)],
                 "Brush pen": [(32, 0.4, 8, (36, 36, 40), 0), (10, 9, 11, STEEL, 1)], "Calligraphy pen": [(22, 9, 7, (226, 186, 92), 1), (14, 8, 9, DARK, 1)]}[n]
        return front + [(150, 11, 13, body, 1)]
    if n == "Mechanical pencil":
        return [(9, 0.9, 0.9, DARK, 0), (17, 2, 8, STEEL, 1), (34, 10, 10, (70, 74, 82), 1), (6, 10, 10, STEEL, 1), (120, 10, 10, (44, 84, 150), 1)]
    if t.group == "Pencils":
        body = {"HB pencil": (236, 180, 40), "2B pencil": (40, 92, 68), "6B pencil": (44, 46, 54), "Shading pencil": (120, 60, 44), "Colored pencil": c}[n]
        k = {"6B pencil": 1.2, "Shading pencil": 1.35}.get(n, 1)
        return [(11 * k, 0.8, 4 * k, c, 0), (24 * k, 4 * k, 13 * k, WOOD, 0), (150, 13 * k, 13 * k, body, 1)]
    if n == "Wax crayon":
        return [(22, 5, 13, c, 0), (8, 16, 16, c, 1), (10, 16, 16, tuple(int(v * 0.6) for v in c), 1), (120, 16, 16, tuple(min(255, int(v * 1.2) + 20) for v in c), 0)]
    if n == "Oil pastel":
        return [(26, 14, 16, c, 0), (130, 18, 18, (238, 232, 214), 0)]
    if t.group == "Crayon, pastel":
        return [(140, 15, 15, c, 0)]
    if n == "Blending stump":
        return [(34, 1.5, 14, (150, 147, 142), 0), (130, 14, 14, PAPER, 0)]
    if n == "Kneaded eraser":
        return [(26, 9, 26, (150, 158, 168), 0), (34, 26, 30, (150, 158, 168), 0), (22, 30, 16, (150, 158, 168), 0)]
    return [(40, 20, 20, WHITE, 0), (110, 22, 22, (48, 96, 176), 1)]


def add_icon(t, image):
    """Draw the tool over its painted stroke"""
    k, n = 4, 800
    y, x = np.mgrid[0:n, 0:n] / k + 0.5 / k
    dx, dy = x - TIP[0], y - TIP[1]
    angle = math.radians(47)
    u = dx * math.cos(angle) - dy * math.sin(angle)
    v = dx * math.sin(angle) + dy * math.cos(angle)
    out = np.asarray(image.convert("RGB").resize((n, n), Image.LANCZOS)).astype(np.float32)
    whole = np.zeros((n, n), np.float32)
    layers, start = [], 0
    for length, w0, w1, c, gloss in pieces(t):
        half = w0 + (w1 - w0) * np.clip((u - start) / length, 0, 1)
        inside = (u >= start) & (u < start + length) & (np.abs(v) <= half)
        side = v / np.maximum(half, 0.01)
        light = 1.06 - 0.42 * np.clip(side + 0.15, 0, 1) ** 1.6 - 0.14 * np.clip(-side - 0.45, 0, 1)
        shine = gloss * 0.45 * np.exp(-((side + 0.42) / 0.13) ** 2)
        paint = np.clip(np.array(c, np.float32) * light[..., None] + 255 * shine[..., None], 0, 255)
        layers.append((inside, paint))
        whole = np.maximum(whole, inside)
        start += length
    shadow = np.asarray(Image.fromarray((whole * 255).astype(np.uint8)).transform((n, n), Image.AFFINE, (1, 0, -4 * k, 0, 1, -5 * k))
                        .filter(ImageFilter.GaussianBlur(3.5 * k)), np.float32) / 255
    out *= 1 - 0.34 * shadow[..., None]
    for inside, paint in layers:
        out[inside] = paint[inside]
    return Image.fromarray(out.astype(np.uint8)).resize((200, 200), Image.LANCZOS)


SHOWN = [("markers", (0, 11)), ("pens-pencils", (11, 25)), ("crayons-helpers", (25, 32))]
ROW, LEFT = 118, 330


def show():
    """Test strokes for every tool: light to firm, scribble, crossing strokes, leaning pen"""
    jobs, made = [], make_tools.tools()
    for name, (first, last) in SHOWN:
        strokes = []
        for i, t in enumerate(made[first:last]):
            y = 30 + ROW * i + ROW // 2
            s = {"tool": t.title, "color": colour(t), "size": {"Broad paint marker": 28, "Shading pencil": 100}.get(t.name, min(t.size, 80))}
            if t.group == "Pencil helpers":
                strokes.append({"tool": "q4) 6B pencil", "color": "#2a2c31", "size": 90, "points": zigzag(LEFT + 10, 1470, y - 40, y + 40, 7, lambda _: 0.75, 58)})
            elif t.name in ("Medium paint marker", "Gel pen", "Dry paint marker"):
                strokes.append({"tool": "m4) Broad paint marker", "color": "#26324f", "size": 40, "points": wave(LEFT + 520, LEFT + 745, y, 0, lambda x: 1)})
            strokes.append({**s, "points": wave(LEFT + 20, LEFT + 470, y, 20, lambda x: 0.05 + 0.95 * x, 120)})
            light = "#ffffff" if t.name in ("Medium paint marker", "Gel pen", "Dry paint marker") else s["color"]
            strokes.append({**s, "color": light, "points": zigzag(LEFT + 545, LEFT + 720, y - 26, y + 26, 5 if s["size"] > 12 else 9, lambda x: 0.4 + 0.4 * x)})
            strokes.append({**s, "points": wave(LEFT + 800, LEFT + 930, y - 8, 0, lambda x: 0.65)})
            strokes.append({**s, "points": [[LEFT + 865 + 0.01 * k, y - 34 + k * 2, 0.65, 0, 0, 0.3] for k in range(35)]})
            strokes.append({**s, "points": wave(LEFT + 990, LEFT + 1140, y, 14, lambda x: 0.6, tilt=58)})
        jobs.append({"out": name + ".png", "w": 1500, "h": 40 + ROW * (last - first), "strokes": strokes})
    return jobs


def label(path):
    """Names next to the strokes painted by show()"""
    fonts = [ImageFont.truetype("DejaVuSans-Bold.ttf", 19), ImageFont.truetype("DejaVuSans.ttf", 15)]
    made = make_tools.tools()
    for name, (first, last) in SHOWN:
        image = Image.open(os.path.join(path, name + ".png")).convert("RGB")
        draw = ImageDraw.Draw(image)
        for i, t in enumerate(made[first:last]):
            y = 30 + ROW * i + ROW // 2
            icon = add_icon(t, Image.open(os.path.join(path, t.file + ".png"))) if os.path.exists(os.path.join(path, t.file + ".png")) \
                else Image.open(os.path.join(make_tools.HERE, "thumbs", t.file + ".png"))
            image.paste(icon.convert("RGB").resize((96, 96), Image.LANCZOS), (16, y - 48))
            words, lines = t.about.split(), [""]
            for w in words:
                if len(lines[-1]) + len(w) > 24:
                    lines.append("")
                lines[-1] += (" " if lines[-1] else "") + w
            draw.text((124, y - 14 - 9 * len(lines)), t.name.replace(" paint marker", " paint"), (30, 32, 38), fonts[0])
            for n, line in enumerate(lines):
                draw.text((124, y + 14 - 9 * len(lines) + 19 * n), line, (100, 104, 112), fonts[1])
        image.save(os.path.join(path, name + ".jpg"), quality=90)


def main():
    what, path = sys.argv[1:]
    if what == "adopt":
        folder = os.path.join(make_tools.HERE, "thumbs")
        os.makedirs(folder, exist_ok=True)
        for t in make_tools.tools():
            add_icon(t, Image.open(os.path.join(path, t.file + ".png"))).save(os.path.join(folder, t.file + ".png"), optimize=True)
        return
    if what == "label":
        label(path)
        return
    with open(path, "w") as f:
        json.dump({"thumbs": thumbs, "show": show}[what](), f)


if __name__ == "__main__":
    main()
