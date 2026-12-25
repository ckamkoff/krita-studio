#!/usr/bin/env python3
"""Make Procreate-style test files: python3 make_brushes.py <folder>

The settings use the names and the binary format of real files, the images are
drawn here, so there is nothing in them that belongs to someone else.
"""
import io
import math
import plistlib
import random
import sys
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

UID = plistlib.UID


def archive(settings, curves=()):
    """What NSKeyedArchiver makes of a brush"""
    objects = ["$null", None]

    def add(value):
        objects.append(value)
        return UID(len(objects) - 1)

    brush = {}
    for key, value in settings.items():
        brush[key] = add(value) if isinstance(value, str) else UID(0) if value is None else value
    for key, points in curves:
        refs = [add("{%f, %f}" % p) for p in points]
        array = add({"NS.objects": refs, "$class": add({"$classname": "NSArray", "$classes": ["NSArray", "NSObject"]})})
        brush[key] = add({"points": array, "$class": add({"$classname": "ValkyrieMagnitudinalCurve", "$classes": []})})
    brush["$class"] = add({"$classname": "SilicaBrush", "$classes": ["SilicaBrush", "NSObject"]})
    objects[1] = brush
    return plistlib.dumps({"$version": 100000, "$archiver": "NSKeyedArchiver", "$top": {"root": UID(1)},
                           "$objects": objects}, fmt=plistlib.FMT_BINARY)


def png(image):
    data = io.BytesIO()
    image.save(data, "PNG")
    return data.getvalue()


BASE = dict(minSize=0.01, maxSize=0.6, paintSize=0.6, minOpacity=0.0, maxOpacity=1.0, paintOpacity=1.0, plotSpacing=0.08,
            plotJitter=0.0, shapeAngle=0.0, shapeRotation=0.0, shapeRandomise=False, shapeScatter=0.0, shapeInverted=False,
            shapeRoundness=1.0, dynamicsPressureSize=0.0, dynamicsPressureOpacity=0.0, dynamicsSpeedSize=0.0,
            dynamicsGlazedFlow=1.0, textureScale=0.4, textureInverted=False, textureMovement=1.0, grainDepth=1.0,
            bundledShapePath=None, bundledGrainPath=None)


def main(folder):
    folder.mkdir(parents=True, exist_ok=True)
    rng = random.Random(5)

    leaf = Image.new("L", (300, 300))
    ImageDraw.Draw(leaf).polygon([(150 + 45 * math.sin(t / 50 * math.pi), 10 + 5.6 * (t if t <= 50 else 100 - t))
                                  for t in range(101)], fill=255)
    speckle = Image.effect_noise((256, 256), 130).filter(ImageFilter.GaussianBlur(1.2)).point(lambda v: max(0, min(255, (v - 118) * 14)))
    disc = Image.new("L", (400, 400))
    draw = ImageDraw.Draw(disc)
    for _ in range(900):
        a, r = rng.random() * 6.283, 185 * math.sqrt(rng.random())
        x, y, s = 200 + r * math.cos(a), 200 + r * math.sin(a), rng.uniform(3, 11)
        draw.ellipse((x - s, y - s, x + s, y + s), fill=rng.randint(90, 255))

    brushes = [
        ("Leaf Trail", dict(BASE, plotSpacing=0.7, shapeRotation=1.0, dynamicsPressureSize=0.5), leaf, None, ()),
        ("Grainy Chalk", dict(BASE, shapeRandomise=True, shapeScatter=1.0, plotSpacing=0.12), disc, speckle,
         [("dynamicsPressureOpacityCurve", [(0, 0), (0.5, 0.8), (1, 1)])]),
        ("Pocket Liner", dict(BASE, maxSize=0.2, dynamicsPressureSize=1.0, grainDepth=0.0, bundledShapePath="Hard-Round.png",
                              dynamicsMix=0.4), None, None,
         [("dynamicsPressureSizeCurve", [(0, 0), (0.3, 0.6), (1, 1)])]),
    ]
    with zipfile.ZipFile(folder / "Test Set.brushset", "w", zipfile.ZIP_DEFLATED) as out:
        out.writestr("brushset.plist", plistlib.dumps({"name": "Test Set", "brushes": ["AAA-3", "AAA-1", "AAA-2"]},
                                                       fmt=plistlib.FMT_BINARY))
        for i, (name, settings, shape, grain, curves) in enumerate(brushes, 1):
            data = archive(dict(settings, name=name), curves)
            out.writestr(f"AAA-{i}/Brush.archive", data)
            out.writestr(f"AAA-{i}/Reset/Brush.archive", data)
            if shape:
                out.writestr(f"AAA-{i}/Shape.png", png(shape))
            if grain:
                out.writestr(f"AAA-{i}/Grain.png", png(grain))
    good = archive(dict(BASE, name="Größe & <Ünicode>"))
    with zipfile.ZipFile(folder / "single.brush", "w") as out:
        out.writestr("Brush.archive", good)
        out.writestr("Shape.png", png(leaf))

    # a photo of white paper as a phone takes it: hardly any contrast, light from one side
    side = (1600, 1200)
    grain = Image.effect_noise(side, 60).filter(ImageFilter.GaussianBlur(2.2)).point(lambda v: max(0, min(255, (v - 128) * 2 + 128)))
    light = Image.linear_gradient("L").rotate(30, Image.BICUBIC).crop((60, 60, 196, 196)).resize(side, Image.BICUBIC)
    photo = Image.blend(Image.blend(grain, light, 0.8), Image.new("L", side, 255), 0.55)
    photo.convert("RGB").save(folder / "photo of paper.jpg", quality=88)
    Image.new("RGB", (800, 800), (240, 238, 230)).save(folder / "flat.png")

    # damaged ones: must be refused, not crash
    (folder / "notzip.brush").write_bytes(b"hello")
    for i in range(60):
        bad = bytearray(good)
        for _ in range(rng.randint(1, 12)):
            bad[rng.randrange(8, len(bad)) if i % 2 else len(bad) - 1 - rng.randrange(32)] = rng.randrange(256)
        with zipfile.ZipFile(folder / f"damaged-{i:02}.brush", "w") as out:
            out.writestr("Brush.archive", bytes(bad[:rng.randrange(8, len(bad))] if i % 5 == 0 else bad))
    # a list that contains itself many times over
    bomb = b"bplist00" + b"".join(bytes([0xAA] + [min(i + 1, 12)] * 10) for i in range(13))
    offsets = bytes(8 + 11 * i for i in range(13))
    bomb += offsets + bytes(6) + bytes([1, 1]) + (13).to_bytes(8, "big") + bytes(8) + (8 + 143).to_bytes(8, "big")
    with zipfile.ZipFile(folder / "damaged-loop.brush", "w") as out:
        out.writestr("Brush.archive", bomb)


main(Path(sys.argv[1]))
