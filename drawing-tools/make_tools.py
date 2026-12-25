#!/usr/bin/env python3
"""Generate the Krita Studio drawing tools: paint markers, markers, pens,
pencils, crayons and helpers, as one Krita resource bundle.

Tips and grain are computed here, not scanned, and the brush settings are
written from scratch, so there is nothing to license; the results are CC0.
Output is deterministic.

    python3 drawing-tools/make_tools.py [output.bundle] [--unpacked <folder>]

Sizes are real ones: at 300 dpi a 2.5 mm marker draws a 30 pixel line.
The pictures shown in the brush panel are in thumbs/, painted by Krita itself
(see tests/selftest, test `tools`). A tool without one gets a plain dot.

Needs numpy and Pillow.
"""
import argparse
import base64
import hashlib
import io
import os
import re
import struct
import sys
import zipfile
from xml.sax.saxutils import escape, quoteattr

import numpy as np
from PIL import Image, PngImagePlugin

HERE = os.path.dirname(os.path.abspath(__file__))
BUNDLE = os.path.join(HERE, "../studio-src/krita/data/bundles/Krita_Studio_Drawing_Tools.bundle")
sys.path.insert(0, os.path.join(HERE, "../papers"))
import make_papers as papers  # noqa: E402  (seamless noise)

# ------------------------------------------------------------------- tips
#
# Grey tips: black paints, white doesn't. Lightness tips have an alpha channel
# too; their grey makes the paint lighter or darker, 127 leaves it alone.


def grid(w, h=None):
    h = h or w
    y, x = np.meshgrid((np.arange(h) + 0.5) / h * 2 - 1, (np.arange(w) + 0.5) / w * 2 - 1, indexing="ij")
    return x, y


def smooth(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def patch(rng, w, h, wavelength, width=0.4, stretch=1.0):
    return papers.noise(rng, wavelength, width, stretch)[:h, :w]


def grey_tip(paint):
    return Image.fromarray((255 - np.clip(paint, 0, 1) * 255 + 0.5).astype(np.uint8), "L")


def light_tip(alpha, light):
    """light: -1 (black) .. 0 (the paint's own colour) .. 1 (white)"""
    grey = np.clip(127 + light * 127, 0, 255).astype(np.uint8)
    a = (np.clip(alpha, 0, 1) * 255 + 0.5).astype(np.uint8)
    grey = np.broadcast_to(grey, a.shape)
    return Image.fromarray(np.dstack([grey, grey, grey, a]), "RGBA")


def box(x, y, half_w, half_h, corner):
    """Distance to a rounded box, negative inside"""
    dx, dy = np.abs(x) - half_w + corner, np.abs(y) - half_h + corner
    return np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0) - corner


# Dabs overlap, so what stays visible of a tip that turns with the stroke is its
# trailing edge. Its lightness may therefore only change across the stroke (y).


def ridge(y):
    """Paint piles up a little along both sides of a stroke"""
    return -0.13 * np.exp(-((np.abs(y) - 0.9) / 0.055) ** 2)


def paint_bullet(r):
    """Round felt tip loaded with acrylic"""
    x, y = grid(200)
    d = np.hypot(x, y) + 0.01 * patch(r, 200, 200, 60)
    return light_tip(1 - smooth(d, 0.93, 0.99), ridge(y) + 0.018 * patch(r, 1, 200, 30, 0.6))


def paint_block(r):
    """Flat 15 mm felt block, seen from above, moving to the right"""
    x, y = grid(120, 300)
    d = box(x * 0.4, y, 0.36, 0.97, 0.1)
    streak = patch(r, 1, 300, 26, 0.6) * 0.6 + patch(r, 1, 300, 8, 0.4) * 0.4
    return light_tip(1 - smooth(d, -0.02, 0.005), 0.05 * streak + 0.6 * ridge(y * 0.95))


def paint_chisel(r):
    """Slanted tip. It never turns, so it leaves no ridge."""
    x, y = grid(300, 100)
    d = box(x, y / 3, 0.97, 0.31, 0.09)
    return light_tip(1 - smooth(d, -0.018, 0.004), 0 * d)


def drop(x, y):
    """How far inside the pointed oval of a pressed brush tip, 1 in the middle"""
    return (1 - np.abs(x) ** 1.7) * 0.96 - np.abs(y)


def paint_brush(r):
    """Soft nylon brush tip pressed down"""
    x, y = grid(260, 170)
    return light_tip(smooth(drop(x, y), 0, 0.05), 0.045 * patch(r, 1, 170, 9, 0.5) + ridge(y))


def ink_brush(r):
    """A soft pointed tip, wet enough to leave solid ink"""
    return grey_tip(smooth(drop(*grid(220, 160)), 0, 0.12))


def streaks(r):
    """Hairs of a tip that is running dry: each one carries its own amount of paint"""
    x, y = grid(80, 300)
    load = patch(r, 1, 300, 13, 0.7) * 0.75 + patch(r, 1, 300, 5, 0.4) * 0.45
    load = np.clip(0.62 + 0.34 * load - 0.35 * np.abs(y) ** 4, 0, 1)
    d = box(x * 0.27, y, 0.25, 0.97, 0.12)
    return grey_tip((1 - smooth(d, -0.03, 0.0)) * load)


def lead(r):
    """Worn graphite point: soft disc with a crumbly surface"""
    x, y = grid(200)
    d = np.hypot(x, y) + 0.05 * patch(r, 200, 200, 30)
    return grey_tip((1 - smooth(d, 0.45, 0.98)) * np.clip(0.86 + 0.14 * patch(r, 200, 200, 12), 0, 1))


def lead_side(r):
    """The side of the lead: long, soft, fading towards the tip"""
    x, y = grid(300, 120)
    d = np.hypot(x, y * 1.02) + 0.04 * patch(r, 300, 120, 40)
    body = (1 - smooth(d, 0.25, 0.98)) * (0.8 + 0.2 * smooth(-x, -0.8, 0.8))
    return grey_tip(body * np.clip(0.9 + 0.12 * patch(r, 300, 120, 14), 0, 1))


def wax(r):
    """Blunt crayon with a chipped edge"""
    x, y = grid(220)
    d = np.hypot(x, y) + 0.05 * patch(r, 220, 220, 44)
    return grey_tip((1 - smooth(d, 0.7, 0.96)) * np.clip(0.93 + 0.1 * patch(r, 220, 220, 16), 0, 1))


def stick(r):
    """Charcoal or pastel stick lying on its long edge"""
    x, y = grid(300, 110)
    d = box(x, y / 2.7, 0.95, 0.33, 0.08) + 0.012 * patch(r, 300, 110, 30)
    return grey_tip((1 - smooth(d, -0.13, 0.0)) * np.clip(0.84 + 0.17 * patch(r, 300, 110, 15), 0, 1))


def felt(r):
    x, y = grid(200)
    d = np.hypot(x, y) + 0.02 * patch(r, 200, 200, 28)
    return grey_tip(1 - smooth(d, 0.8, 0.99))


TIPS = {f.__name__: f for f in (paint_bullet, paint_block, paint_chisel, paint_brush, ink_brush, streaks, lead, lead_side,
                                wax, stick, felt)}

# ------------------------------------------------------------------ grain
# Height maps like the papers: white is high and catches pigment first.


def pencil_grain(r):
    return papers.levels(papers.noise(r, 4.2, 0.45) + 0.7 * papers.noise(r, 8, 0.4) + 0.2 * papers.noise(r, 80), 0.05, 0.95)


def crayon_grain(r):
    a = papers.noise(r, 8, 0.4) + 0.55 * papers.noise(r, 17, 0.4) + 0.3 * papers.noise(r, 4, 0.4)
    return papers.levels(papers.dimples(a, 0.3), 0.02, 0.98)


def paint_film(r):
    """Dried acrylic isn't perfectly even: faint clouds and fibres. Middle grey = no change."""
    a = papers.noise(r, 90, 0.6) + 0.6 * papers.noise(r, 22, 0.5) + 0.5 * papers.noise(r, 5, 0.5)
    return papers.levels(a, 0.3, 0.7)


GRAINS = {f.__name__: f for f in (pencil_grain, crayon_grain, paint_film)}


def png(image):
    out = io.BytesIO()
    image.save(out, "PNG", optimize=True)
    return out.getvalue()


def gih(name, images):
    """An animated tip: Krita picks one of the pictures at random for every dab"""
    out = [f"studio {name}\n{len(images)} ncells:{len(images)} dim:1 rank0:{len(images)} sel0:random\n".encode()]
    for i, image in enumerate(images):
        label = f"studio {name} {i + 1}".encode() + b"\0"
        light = image.mode == "RGBA"
        data = image.tobytes() if light else (255 - np.asarray(image)).tobytes()
        out.append(struct.pack(">7I", 28 + len(label), 2, image.width, image.height, 4 if light else 1, 0x47494D50, 10))
        out.append(label + data)
    return b"".join(out)


# --------------------------------------------------------------- settings

ALWAYS = dict(pressure="0,0;1,1;")
LINEAR = "0,0;1,1;"
# Tilt ("declination") is 1 for an upright pen and 0 for one lying flat. People
# hold a pen at about 0.55-0.65, so shading with the side starts below 0.5.
UPRIGHT = "0,0.12;0.3,0.2;0.5,0.95;0.6,1;1,1;"

MULTIPLY, SUBTRACT, LIGHTNESS, HEIGHT, LINEAR_HEIGHT, HEIGHT_PS, LINEAR_HEIGHT_PS = 0, 1, 2, 12, 13, 14, 15
BUILD_UP, WASH, CLAMP = 1, 2, 3


def number(v):
    return ("true" if v else "false") if isinstance(v, bool) else f"{v:g}" if isinstance(v, float) else str(v)


def sensor_xml(sensors):
    def one(tag, name, curve):
        extra = ""
        if isinstance(curve, tuple):
            curve, extra = curve
        return f'<{tag} id="{name}"{extra}><curve>{curve}</curve></{tag}>'
    if len(sensors) == 1:
        (name, curve), = sensors.items()
        return "<!DOCTYPE params>" + one("params", name, curve)
    inner = "".join(one("ChildSensor", n, c) for n, c in sensors.items())
    return f'<!DOCTYPE params><params id="sensorslist">{inner}</params>'


def option(name, value=1.0, **sensors):
    """One dynamic setting: a strength, and the sensors that lower it"""
    out = {"Pressure" + name: True, name + "Value": float(value), name + "UseCurve": bool(sensors),
           name + "UseSameCurve": False, name + "curveMode": 0, name + "commonCurve": LINEAR}
    out[name + "Sensor"] = sensor_xml(sensors or ALWAYS)
    return out


ALONG = {"drawingangle": (LINEAR, ' fanCornersEnabled="0" fanCornersStep="30" angleOffset="0" lockedAngleMode="0"')}
SPIN = {"fuzzy": LINEAR}
# The first dab doesn't know yet which way the stroke goes: keep it small
START = ("0,0.4;0.45,0.4;0.5,1;1,1;", ' periodic="0" length="2"')


# Breaks up the pattern that a tip leaves when it always lies the same way
WOBBLE = option("Rotation", 0.035, fuzzy=LINEAR)


def disc(size, edge=0.9, ratio=1.0, angle=0.0, spacing=0.05, shape="circle"):
    """Computed tip. edge: how much of the radius is solid."""
    return (f'<Brush type="auto_brush" BrushVersion="2" spacing="{spacing:g}" useAutoSpacing="0" autoSpacingCoeff="1" '
            f'angle="{np.radians(angle):g}" density="1" randomness="0"><MaskGenerator type="{shape}" id="default" '
            f'diameter="{size:g}" ratio="{ratio:g}" hfade="{edge:g}" vfade="{edge:g}" spikes="2" antialiasEdges="1"/></Brush>')


class Tool:
    def __init__(self, group, order, name, about, tip, size, spacing=0.05, angle=0.0, mode=CLAMP, blend="normal",
                 opacity=1.0, engine="paintbrush", grain=None, grain_mode=HEIGHT, grain_scale=1.0, grain_contrast=1.0, grip=None,
                 own_texture=False, options=(), extra=None, erase=False):
        self.group, self.name, self.about, self.size = group, name, about, size
        self.title = f"{order}) {name}"
        self.file = re.sub(r"\W+", "_", f"studio {name}").strip("_").lower()
        s = self.settings = {"paintop": engine, "CompositeOp": "erase" if erase else blend, "EraserMode": False,
                             "PaintOpAction": mode, "ColorSource/Type": "plain", "Texture/Pattern/Enabled": bool(grain),
                             "PaintOpSettings/isAirbrushing": False, "PaintOpSettings/ignoreSpacing": False,
                             "KisPrecisionOption/precisionLevel": 5, "KisPrecisionOption/AutoPrecisionEnabled": False,
                             "MaskingBrush/Enabled": False}
        s.update(option("Opacity", opacity))
        s.update(option("Flow", 1.0))
        self.tip = None if tip.startswith("<Brush") else tip
        self.image_tip = (tip, spacing, angle) if self.tip else None
        if not self.tip:
            s["brush_definition"] = tip
        self.grain = grain
        if grain:
            s.update({"Texture/Pattern/Scale": float(grain_scale), "Texture/Pattern/Brightness": 0.0,
                      "Texture/Pattern/Contrast": float(grain_contrast), "Texture/Pattern/NeutralPoint": 0.5,
                      "Texture/Pattern/CutoffPolicy": 0, "Texture/Pattern/CutoffLeft": 0,
                      "Texture/Pattern/CutoffRight": 255, "Texture/Pattern/TexturingMode": grain_mode,
                      "Texture/Pattern/UseSoftTexturing": False,
                      # the height modes paint where the texture is dark
                      "Texture/Pattern/Invert": grain_mode == SUBTRACT or grain_mode >= HEIGHT,
                      "Texture/Pattern/AutoInvertOnErase": False,
                      "Texture/Pattern/OffsetX": 0, "Texture/Pattern/OffsetY": 0,
                      "Texture/Pattern/isRandomOffsetX": False, "Texture/Pattern/isRandomOffsetY": False})
            s.update(grip or option("Texture/Strength/", 1.0))
        if own_texture:
            s["Studio/OwnTexture"] = True
        for o in options:
            s.update(o)
        s.update(extra or {})

    def finish(self, tips, grains):
        s = self.settings
        if self.image_tip:
            name, spacing, angle = self.image_tip
            data, width, light = tips[name]
            animated = data.startswith(b"studio")  # several tips in one file, see gih()
            kind, file = ("gbr_brush", f"studio_{name}.gih") if animated else ("png_brush", f"studio_{name}.png")
            s["brush_definition"] = (
                f'<Brush type="{kind}" BrushVersion="2" filename="{file}" '
                f'md5sum="{hashlib.md5(data).hexdigest()}" scale="{self.size / width:g}" spacing="{spacing:g}" '
                f'useAutoSpacing="0" autoSpacingCoeff="1" angle="{np.radians(angle):g}" '
                f'brushApplication="{2 if light else 0}" AdjustmentMidPoint="127" BrightnessAdjustment="0" '
                f'ContrastAdjustment="0" AutoAdjustMidPoint="0" AdjustmentVersion="2"/>')
            s["requiredBrushFile"] = file
            s["requiredBrushFilesList"] = file
        if self.grain:
            md5 = hashlib.md5(grains[self.grain]).hexdigest()
            s["Texture/Pattern/PatternMD5"] = base64.b64encode(bytes.fromhex(md5)).decode()
            s["Texture/Pattern/PatternMD5Sum"] = md5
            s["Texture/Pattern/PatternFileName"] = f"studio_{self.grain}.png"
            s["Texture/Pattern/Name"] = f"studio_{self.grain}"

    def kpp(self):
        params = "".join(
            f' <param name={quoteattr(k)} type="{"string" if isinstance(v, str) else "internal"}">'
            + (f"<![CDATA[{v}]]>" if isinstance(v, str) else number(v)) + "</param>\n"
            for k, v in sorted(self.settings.items()))
        xml = f'<Preset paintopid="{self.settings["paintop"]}" name={quoteattr(self.title)}>\n{params}</Preset>\n'
        thumb = os.path.join(HERE, "thumbs", self.file + ".png")
        if os.path.exists(thumb):
            image = Image.open(thumb).convert("RGB")
        else:
            x, y = grid(200)
            image = Image.fromarray((255 * smooth(np.hypot(x, y), 0.3, 0.33)).astype(np.uint8), "L").convert("RGB")
        text = PngImagePlugin.PngInfo()
        text.add_text("version", "2.2")
        text.add_text("preset", xml)
        out = io.BytesIO()
        image.save(out, "PNG", pnginfo=text, optimize=True)
        return out.getvalue()


# ------------------------------------------------------------------ tools

PAINT, MARKERS, PENS, PENCILS, STICKS, HELPERS = (
    "Paint markers", "Ink markers", "Pens", "Pencils", "Crayon, pastel", "Pencil helpers")

# A dry tool only touches the high points of the paper. "reach" is how far down
# it gets, from the lightest touch to full pressure.


def reach(light, middle, firm, tilt=None):
    sensors = {"pressure": f"0,{light:g};0.5,{middle:g};1,{firm:g};"}
    if tilt:
        sensors["declination"] = tilt
    return option("Texture/Strength/", 1.0, **sensors)


# Dried acrylic, very slightly uneven
FILM = dict(grain="paint_film", grain_mode=LIGHTNESS, grip=option("Texture/Strength/", 0.05))


def tools():
    return [
        # Acrylic paint markers: opaque, they cover what is below, light over
        # dark too, and don't get darker where strokes cross.
        Tool(PAINT, "m1", "Fine paint marker", "0.7 mm", disc(8, 0.86), 8,
             options=[option("Size", 1.0, pressure="0,0.8;0.5,0.95;1,1;")], **FILM),
        Tool(PAINT, "m2", "Medium paint marker", "2.5 mm bullet tip", "paint_bullet", 30, spacing=0.04,
             options=[option("Size", 1.0, pressure="0,0.84;0.4,0.95;1,1;"), option("Rotation", 1.0, **ALONG)], **FILM),
        Tool(PAINT, "m3", "Chisel paint marker", "8 mm slanted tip", "paint_chisel", 95, spacing=0.02, angle=45,
             options=[option("Size", 1.0, pressure="0,0.93;1,1;")], **FILM),
        Tool(PAINT, "m4", "Broad paint marker", "15 mm block tip", "paint_block", 71, spacing=0.04,
             options=[option("Size", 1.0, pressure="0,0.94;1,1;", fade=START), option("Rotation", 1.0, **ALONG)], **FILM),
        Tool(PAINT, "m5", "Brush paint marker", "soft brush tip, thin to thick", "paint_brush", 76, spacing=0.02,
             options=[option("Size", 1.0, pressure="0,0.06;0.35,0.36;1,1;", fade=START), option("Rotation", 1.0, **ALONG)], **FILM),
        Tool(PAINT, "m6", "Dry paint marker", "streaky, catches the paper", "streaks", 24, spacing=0.04,
             grain="crayon_grain", grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.06, 0.13, 0.3), grain_contrast=0.55,
             options=[option("Rotation", 1.0, **ALONG), option("Size", 1.0, pressure="0,0.86;1,1;", fade=START)]),
        Tool(PAINT, "m7", "Wet paint marker", "still wet: mixes with the paint below", "paint_bullet", 40, spacing=0.06,
             engine="colorsmudge", mode=BUILD_UP,
             options=[option("Rotation", 1.0, **ALONG), option("SmudgeRate", 0.86),
                      option("ColorRate", 0.34, pressure="0,0.06;0.5,0.5;1,1;"),
                      option("Size", 1.0, pressure="0,0.8;1,1;")],
             extra={"SmudgeRateMode": 0, "SmudgeRateSmearAlpha": False, "SmudgeRateUseNewEngine": True,
                    "MergedPaint": False, "Studio/OwnTexture": True}),

        # Ink markers: see-through, even within a stroke, darker where strokes cross
        Tool(MARKERS, "n1", "Brush marker", "see-through, soft brush tip", disc(46, 0.84), 46, spacing=0.03,
             mode=WASH, blend="multiply", opacity=0.5,
             options=[option("Size", 1.0, pressure="0,0.1;0.4,0.45;1,1;")]),
        Tool(MARKERS, "n2", "Chisel marker", "see-through, 7 mm slanted tip",
             disc(84, 0.9, 0.36, 45, 0.02, "rect"), 84, mode=WASH, blend="multiply", opacity=0.5),
        Tool(MARKERS, "n3", "Highlighter", "bright, text stays readable", disc(60, 0.92, 0.3, 60, 0.02, "rect"), 60,
             mode=WASH, blend="multiply", opacity=0.85),
        Tool(MARKERS, "n4", "Felt-tip pen", "1 mm, soft edge, soaks in a little", "felt", 13, spacing=0.06, mode=WASH,
             opacity=0.9, own_texture=True, grain="pencil_grain", grain_mode=MULTIPLY,
             grip=option("Texture/Strength/", 1.0), extra={"Texture/Pattern/UseSoftTexturing": True,
                                                           "Texture/Strength/Value": 0.16},
             options=[option("Size", 1.0, pressure="0,0.72;1,1;"), option("Rotation", 1.0, **SPIN)]),

        Tool(PENS, "p1", "Technical pen", "0.4 mm, same width always", disc(5, 0.8, spacing=0.08), 5),
        Tool(PENS, "p2", "Fineliner", "0.6 mm, a little pressure", disc(7, 0.8, spacing=0.07), 7,
             options=[option("Size", 1.0, pressure="0,0.62;1,1;")]),
        Tool(PENS, "p3", "Ballpoint", "press lightly to shade, hatch to build up", disc(5.5, 0.55, spacing=0.08), 5.5,
             options=[option("Size", 1.0, pressure="0,0.72;1,1;"),
                      option("Opacity", 0.94, pressure="0,0.04;0.3,0.34;0.7,0.86;1,1;")],
             grain="pencil_grain", grain_scale=0.8, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.12, 0.18, 0.3)),
        Tool(PENS, "p4", "Gel pen", "smooth and covering; try white on dark", disc(8, 0.82, spacing=0.06), 8,
             options=[option("Size", 1.0, pressure="0,0.86;1,1;")]),
        Tool(PENS, "p5", "Fountain pen", "springy nib, ink pools when you slow down", disc(14, 0.84, 0.5, 40, 0.04), 14,
             mode=WASH, options=[option("Size", 1.0, pressure="0,0.3;0.5,0.62;1,1;"),
                                 option("Opacity", 1.0, speed="0,1;0.35,0.9;1,0.72;")]),
        Tool(PENS, "p6", "Dip pen", "flexible nib, hairline to swelling line", disc(20, 0.86, spacing=0.03), 20,
             options=[option("Size", 1.0, pressure="0,0.05;0.45,0.22;0.8,0.65;1,1;")]),
        Tool(PENS, "p7", "Brush pen", "ink brush, hairline to broad", "ink_brush", 52, spacing=0.03,
             options=[option("Size", 1.0, pressure="0,0.06;0.4,0.35;1,1;", fade=START), option("Rotation", 1.0, **ALONG)]),
        Tool(PENS, "p8", "Calligraphy pen", "3.5 mm broad nib at 40 degrees", disc(42, 0.92, 0.14, 40, 0.02, "rect"), 42,
             options=[option("Size", 1.0, pressure="0,0.9;1,1;")]),

        Tool(PENCILS, "q1", "Mechanical pencil", "0.5 mm HB lead", "lead", 7, spacing=0.09, grain="pencil_grain",
             grain_scale=0.7, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.08, 0.13, 0.21),
             options=[option("Rotation", 1.0, **SPIN), option("Opacity", 0.82, pressure="0,0.15;0.4,0.72;1,1;")]),
        Tool(PENCILS, "q2", "HB pencil", "lean it to shade", "lead", 46, spacing=0.09, grain="pencil_grain", grain_scale=0.75,
             grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.06, 0.105, 0.18),
             options=[option("Rotation", 1.0, **SPIN), option("Size", 1.0, declination="0,1;0.25,0.9;0.5,0.24;0.6,0.2;1,0.2;"),
                      option("Opacity", 0.78, pressure="0,0.12;0.4,0.68;1,1;", declination="0,0.65;0.3,0.7;0.55,1;1,1;")]),
        Tool(PENCILS, "q3", "2B pencil", "soft and dark, lean it to shade", "lead", 60, spacing=0.09, grain="pencil_grain",
             grain_scale=0.85, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.055, 0.11, 0.21),
             options=[option("Rotation", 1.0, **SPIN), option("Size", 1.0, pressure="0,0.8;1,1;",
                                                              declination="0,1;0.25,0.9;0.5,0.24;0.6,0.2;1,0.2;"),
                      option("Opacity", 0.9, pressure="0,0.12;0.4,0.72;1,1;", declination="0,0.7;0.3,0.75;0.55,1;1,1;")]),
        Tool(PENCILS, "q4", "6B pencil", "very soft, rich darks", "lead", 90, spacing=0.09, grain="pencil_grain",
             grain_scale=1.0, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.055, 0.105, 0.25),
             options=[option("Rotation", 1.0, **SPIN), option("Size", 1.0, pressure="0,0.7;1,1;",
                                                              declination="0,1;0.25,0.9;0.5,0.28;0.6,0.24;1,0.24;"),
                      option("Opacity", 0.97, pressure="0,0.12;0.4,0.75;1,1;", declination="0,0.75;0.3,0.8;0.55,1;1,1;")]),
        Tool(PENCILS, "q5", "Shading pencil", "broad soft shading without leaning", "lead_side", 130, spacing=0.05,
             grain="pencil_grain", grain_scale=1.2, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.05, 0.09, 0.15), angle=35,
             options=[option("Opacity", 0.72, pressure="0,0.1;0.5,0.65;1,1;")]),
        Tool(PENCILS, "q6", "Colored pencil", "waxy, layers over itself", "lead", 50, spacing=0.09, grain="pencil_grain",
             grain_scale=0.95, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.065, 0.12, 0.26),
             options=[option("Rotation", 1.0, **SPIN), option("Size", 1.0, pressure="0,0.8;1,1;",
                                                              declination="0,1;0.25,0.9;0.5,0.3;0.6,0.26;1,0.26;"),
                      option("Opacity", 0.86, pressure="0,0.08;0.4,0.6;1,1;", declination="0,0.8;0.3,0.85;0.55,1;1,1;")]),

        Tool(STICKS, "r1", "Wax crayon", "chunky, skips over the paper", "wax", 44, spacing=0.07, grain="crayon_grain",
             grain_mode=HEIGHT_PS, grip=reach(0.07, 0.115, 0.24),
             options=[option("Rotation", 1.0, **SPIN), option("Opacity", 0.95, pressure="0,0.55;0.5,0.9;1,1;"),
                      option("Size", 1.0, pressure="0,0.75;1,1;")]),
        Tool(STICKS, "r2", "Oil pastel", "creamy, fills the paper when pressed", "wax", 80, spacing=0.06, grain="crayon_grain",
             grain_scale=1.3, grain_mode=HEIGHT_PS, grip=reach(0.08, 0.125, 0.27),
             options=[option("Rotation", 1.0, **SPIN), option("Opacity", 1.0, pressure="0,0.7;0.4,0.95;1,1;"),
                      option("Size", 1.0, pressure="0,0.8;1,1;")]),
        Tool(STICKS, "r3", "Soft pastel", "powdery, layers softly", "stick", 100, spacing=0.03, angle=30, grain="crayon_grain",
             grain_scale=0.8, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.055, 0.095, 0.19),
             options=[WOBBLE, option("Opacity", 0.9, pressure="0,0.3;0.5,0.78;1,1;")]),
        Tool(STICKS, "r4", "Charcoal stick", "broad side, dusty to black", "stick", 120, spacing=0.025, angle=20,
             grain="pencil_grain", grain_scale=1.7, grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.05, 0.09, 0.22),
             options=[WOBBLE, option("Opacity", 0.96, pressure="0,0.2;0.5,0.75;1,1;")]),

        Tool(HELPERS, "s1", "Blending stump", "smudges pencil and charcoal", disc(44, 0.3, spacing=0.1), 44,
             engine="colorsmudge", mode=BUILD_UP,
             options=[option("SmudgeRate", 0.86, pressure="0,0.4;0.5,0.85;1,1;"), option("Size", 1.0, pressure="0,0.6;1,1;")],
             extra={"PressureColorRate": False, "SmudgeRateMode": 0, "SmudgeRateSmearAlpha": True,
                    "SmudgeRateUseNewEngine": True, "MergedPaint": False}),
        Tool(HELPERS, "s2", "Kneaded eraser", "lifts pencil bit by bit", disc(70, 0.25, spacing=0.08), 70, erase=True,
             mode=WASH, options=[option("Opacity", 0.55, pressure="0,0.05;1,1;")]),
        Tool(HELPERS, "s3", "Eraser", "clean edge, erases fully", disc(40, 0.85, spacing=0.05), 40, erase=True, mode=WASH,
             options=[option("Size", 1.0, pressure="0,0.35;1,1;")]),
    ]


# ----------------------------------------------------------------- bundle

def build(tip_makers=None, grain_makers=None, made=None, seed=7000):
    """Everything in the bundle: path -> bytes, and the finished tools"""
    files = {}
    tips, grains = {}, {}
    for i, (name, make) in enumerate((tip_makers or TIPS).items(), 1):
        image = make(np.random.default_rng(seed + i))
        first = image[0] if isinstance(image, list) else image
        data = gih(name, image) if isinstance(image, list) else png(image)
        tips[name] = (data, first.width, first.mode == "RGBA")
        files[f"brushes/studio_{name}.{'gih' if isinstance(image, list) else 'png'}"] = data
    for i, (name, make) in enumerate((grain_makers or GRAINS).items(), 1):
        height = make(np.random.default_rng(seed + 1000 + i))
        grains[name] = png(Image.fromarray((height * 255 + 0.5).astype(np.uint8), "L"))
        files[f"patterns/studio_{name}.png"] = grains[name]
    made = made or tools()
    for t in made:
        t.finish(tips, grains)
        files[f"paintoppresets/{t.file}.kpp"] = t.kpp()
    return files, made


def write_bundle(path, files, made, title="Krita Studio drawing tools", preview="studio_medium_paint_marker",
                 about="Acrylic paint markers, markers, pens, pencils, crayons and helpers."):
    group = {f"paintoppresets/{t.file}.kpp": t.group for t in made}
    manifest = ['<?xml version="1.0" encoding="UTF-8"?>',
                '<manifest:manifest xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0" manifest:version="1.2">',
                ' <manifest:file-entry manifest:media-type="application/x-krita-resourcebundle" manifest:full-path="/"/>']
    for name, data in sorted(files.items()):
        entry = (f' <manifest:file-entry manifest:media-type="{name.split("/")[0]}" manifest:full-path="{name}" '
                 f'manifest:md5sum="{hashlib.md5(data).hexdigest()}"')
        if name in group:
            entry += f">\n  <manifest:tags>\n   <manifest:tag>{escape(group[name])}</manifest:tag>\n  </manifest:tags>\n </manifest:file-entry>"
        else:
            entry += "/>"
        manifest.append(entry)
    manifest.append("</manifest:manifest>\n")
    meta = f"""<?xml version="1.0" encoding="UTF-8"?>
<meta:meta xmlns:meta="urn:oasis:names:tc:opendocument:xmlns:meta:1.0" xmlns:dc="http://purl.org/dc/elements/1.1/">
 <meta:generator>Krita Studio</meta:generator>
 <meta:bundle-version>1</meta:bundle-version>
 <dc:title>{title}</dc:title>
 <dc:author>Krita Studio</dc:author>
 <dc:description>{about}</dc:description>
 <meta:initial-creator>Krita Studio</meta:initial-creator>
 <dc:creator>Krita Studio</dc:creator>
 <meta:creation-date>25/12/2026</meta:creation-date>
 <meta:dc-date>25/12/2026</meta:dc-date>
 <meta:meta-userdefined meta:name="license" meta:value="CC0-1.0"/>
</meta:meta>
"""
    preview = files[f"paintoppresets/{preview}.kpp"]
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with zipfile.ZipFile(path, "w") as out:
        def add(name, data, how=zipfile.ZIP_DEFLATED):
            info = zipfile.ZipInfo(name, (2026, 12, 25, 0, 0, 0))
            info.compress_type = how
            info.external_attr = 0o644 << 16
            out.writestr(info, data)
        add("mimetype", "application/x-krita-resourcebundle", zipfile.ZIP_STORED)
        for name, data in sorted(files.items()):
            add(name, data)
        add("preview.png", png(Image.open(io.BytesIO(preview)).convert("RGB")))
        add("META-INF/manifest.xml", "\n".join(manifest))
        add("meta.xml", meta)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("bundle", nargs="?", default=BUNDLE)
    p.add_argument("--unpacked", help="also write the single files here")
    a = p.parse_args()
    files, made = build()
    write_bundle(a.bundle, files, made)
    if a.unpacked:
        for name, data in files.items():
            path = os.path.join(a.unpacked, name)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as f:
                f.write(data)
    print(f"{len(made)} tools, {os.path.getsize(a.bundle) // 1024} KB")


if __name__ == "__main__":
    main()
