#!/usr/bin/env python3
"""Generate the Krita Studio art style tools: printmaking, hatching and
scratching, ink wash, watercolor, thick paint and effects, as a second Krita
resource bundle next to the one of make_tools.py.

Tips and grain are computed here, not scanned or taken from other brush packs,
so there is nothing to license; the results are CC0. Output is deterministic.

    python3 drawing-tools/make_styles.py [output.bundle]

The watercolor, ink wash and some printing tools use the blending modes of
studio-src/libs/pigment/compositeops/KoStudioWetEdgeOps.h. Those darken where
the opacity of a stroke is between nothing and full. So a soft edge becomes a
dark rim, and texture that takes away some opacity becomes granulation. They
need the Clamp painting mode: Wash fills the edges and the texture in.

Needs numpy and Pillow.
"""
import argparse
import os

import numpy as np

import make_tools as base
from make_tools import (ALONG, CLAMP, HEIGHT_PS, LINEAR, LINEAR_HEIGHT_PS, MULTIPLY, SPIN, START, WASH, BUILD_UP, Tool, box,
                        disc, grey_tip, grid, light_tip, option, papers, patch, reach, smooth)

BUNDLE = os.path.join(base.HERE, "../studio-src/krita/data/bundles/Krita_Studio_Art_Styles.bundle")
HARD_MIX_SOFTER = 11  # crisp: paint covers the grain that is higher than 1 - 1.5 * strength

WATERCOLOR, INK_WASH, PRINT, NEON = "studio_watercolor_edge", "studio_ink_wash_edge", "studio_print_edge", "studio_neon"

# ------------------------------------------------------------------- tips


def ragged(r, size, wavelength, amount):
    """Distance from the centre of a round tip with an uneven outline"""
    x, y = grid(size)
    return np.hypot(x, y) + amount * patch(r, size, size, wavelength)


def gouge(r):
    """The cut of a U-shaped gouge: clean sides, a slightly torn end"""
    x, y = grid(160, 120)
    d = np.hypot(x * 0.96, y) + 0.03 * patch(r, 160, 120, 26)
    return grey_tip(1 - smooth(d, 0.86, 0.96))


def roller(r):
    """Edge of a rubber roller"""
    x, y = grid(70, 320)
    d = box(x * 0.22, y, 0.2, 0.97, 0.05) + 0.008 * patch(r, 70, 320, 34)
    return grey_tip(1 - smooth(d, -0.03, 0.0))


def burr(r):
    """Drypoint: a sharp line, and beside it the ragged copper that holds more ink"""
    x, y = grid(40, 160)
    line = np.exp(-((y + 0.1) / 0.07) ** 4)
    haze = np.where(y > -0.1, np.exp(-(y + 0.1) / 0.3), 0) * np.clip(0.5 + 0.35 * patch(r, 40, 160, 14), 0, 1) * 0.6
    return grey_tip(np.maximum(line, haze) * (1 - smooth(np.abs(x), 0.4, 1.0)) * (1 - smooth(np.abs(y), 0.75, 1.0)))


def tines(r):
    """Row of scratching needles"""
    x, y = grid(40, 280)
    out = np.zeros_like(x)
    for at in np.linspace(-0.88, 0.88, 7):
        at += r.uniform(-0.05, 0.05)
        out = np.maximum(out, 1 - smooth(np.hypot(x * 0.12, y - at), 0.02, 0.055))
    return grey_tip(out)


def reed(r):
    """Cut end of a reed: flat, with a slit and fibres"""
    x, y = grid(110, 220)
    d = box(x, y * 2, 0.78, 1.86, 0.2) + 0.05 * patch(r, 110, 220, 24)
    fibre = np.clip(0.92 + 0.22 * patch(r, 1, 220, 7, 0.5), 0, 1)
    return grey_tip((1 - smooth(d, -0.1, 0.04)) * fibre)


def drops(r):
    """Flicked ink: specks, round blots, and a few that ran out into a thin tail"""
    out = []
    x, y = grid(180)
    for _ in range(12):
        paint = np.zeros_like(x)
        ragged_edge = 0.07 * patch(r, 180, 180, 22)
        for k in range(r.integers(5, 13)):
            size = 0.014 + 0.17 * r.random() ** 3.4
            a, far = r.uniform(0, 2 * np.pi), r.uniform(0, 0.68)
            dx, dy = x - far * np.cos(a), y - far * np.sin(a)
            along, across = dx * np.cos(a) + dy * np.sin(a), -dx * np.sin(a) + dy * np.cos(a)
            d = np.hypot(along / r.uniform(1, 1.35), across) / size + ragged_edge
            soft = 0.012 / size
            blot = 1 - smooth(d, 1 - soft, 1 + soft)
            if size > 0.05 and r.random() < 0.45:    # tail that ends in its own small drop
                length = size * r.uniform(1.7, 2.6)
                width = size * (0.1 + 0.55 * np.clip(1 - along / length, 0, 1) ** 2.5)
                tail = (along > 0) * (along < length) * (1 - smooth(np.abs(across) - width, -0.008, 0.008))
                end = 1 - smooth(np.hypot(along - length, across) - size * 0.2, -0.008, 0.008)
                blot = np.maximum(blot, np.maximum(tail, end))
            paint = np.maximum(paint, blot)
        out.append(grey_tip(paint))
    return out


def wash_drops(r):
    """Drops with soft edges, so that they dry with a rim"""
    out = []
    x, y = grid(180)
    for _ in range(10):
        paint = np.zeros_like(x)
        for k in range(r.integers(2, 6)):
            size = 0.05 + 0.3 * r.random() ** 2
            a, far = r.uniform(0, 2 * np.pi), r.uniform(0, 0.66 - size / 2)
            d = np.hypot(x - far * np.cos(a), y - far * np.sin(a)) / size + 0.08 * patch(r, 180, 180, 40)
            paint = np.maximum(paint, 1 - smooth(d, 0.62, 1.0))
        out.append(grey_tip(paint))
    return out


def pool(r):
    """A round brush full of water: firm middle, soft uneven edge"""
    return grey_tip(1 - smooth(ragged(r, 260, 52, 0.028), 0.76, 0.97))


def flat_pool(r):
    """Wide flat wash brush"""
    x, y = grid(90, 320)
    d = box(x * 0.28, y, 0.26, 0.95, 0.12) + 0.012 * patch(r, 90, 320, 44)
    return grey_tip(1 - smooth(d, -0.12, 0.0))


def bloom(r):
    """Very wet: a wide fringe that ran into the paper"""
    d = ragged(r, 300, 60, 0.05) + 0.03 * patch(r, 300, 300, 18)
    return grey_tip(1 - smooth(d, 0.3, 0.95))


def loaded(r):
    """Flat brush with ink on one side and water on the other"""
    x, y = grid(80, 320)
    d = box(x * 0.25, y, 0.23, 0.96, 0.1)
    water = smooth(y + 0.1 * patch(r, 1, 320, 40, 0.6), -0.75, 0.95) + 0.05 * patch(r, 1, 320, 9, 0.6)
    return light_tip(1 - smooth(d, -0.05, 0.0), 0.84 * np.clip(water, 0, 1))


def hairs(r):
    """Half dry ink brush: the hairs have split into bundles"""
    x, y = grid(60, 320)
    load = patch(r, 1, 320, 24, 0.6) + 0.8 * patch(r, 1, 320, 8, 0.5) + 0.25
    load = smooth(load - 1.2 * np.abs(y) ** 5, -0.5, 0.35)
    return grey_tip((1 - smooth(np.abs(x), 0.5, 1.0)) * load * (1 - smooth(np.abs(y), 0.9, 1.0)))


def oil_bristles(r):
    """Hog bristles loaded with thick paint. Light comes from above."""
    x, y = grid(90, 280)
    relief = 0.65 * patch(r, 1, 280, 13, 0.5) + 0.45 * patch(r, 1, 280, 6, 0.4) + 0.3 * patch(r, 1, 280, 50, 0.5)
    slope = np.gradient(np.repeat(relief[:, :1], 90, 1), axis=0)
    light = np.clip(-slope / 0.30, -1, 1) * 0.36
    edge = 0.94 + 0.045 * patch(r, 1, 280, 9)
    body = (1 - smooth(np.abs(y), edge - 0.03, edge)) * (1 - smooth(np.abs(x), 0.6, 1.0))
    return light_tip(body * np.clip(0.8 + 0.3 * relief, 0.25, 1), light)


def knife(r):
    """Steel blade: smooth paint, pushed up along both sides"""
    x, y = grid(60, 320)
    light = 0.5 * np.exp(-((y + 0.93) / 0.028) ** 2) - 0.42 * np.exp(-((y - 0.94) / 0.032) ** 2)
    light = light - 0.16 * np.exp(-((y + 0.85) / 0.03) ** 2) + 0.05 * patch(r, 1, 320, 30, 0.7) + 0.05 * patch(r, 1, 320, 5, 0.4)
    return light_tip((1 - smooth(np.abs(y), 0.965, 0.99)) * (1 - smooth(np.abs(x), 0.6, 1.0)), light)


def gouache_flat(r):
    x, y = grid(70, 280)
    d = box(x * 0.25, y, 0.23, 0.96, 0.06) + 0.006 * patch(r, 70, 280, 16)
    streak = 0.045 * patch(r, 1, 280, 10, 0.6) + 0.03 * patch(r, 1, 280, 34, 0.6)
    return light_tip(1 - smooth(d, -0.02, 0.004), streak)


def sponge(r):
    """Natural sponge, dabbed: every dab shows other holes"""
    out = []
    for _ in range(8):
        a = patch(r, 200, 200, 26, 0.5) + 0.7 * patch(r, 200, 200, 10, 0.4) + 0.3 * patch(r, 200, 200, 5, 0.4)
        d = ragged(r, 200, 60, 0.12)
        out.append(grey_tip(smooth(a - 2.4 * smooth(d, 0.45, 1.0), -0.05, 0.35)))
    return out


def foil(r):
    """Torn pieces of gold leaf: flat facets with wrinkles that catch the light"""
    out = []
    x, y = grid(180)
    for _ in range(8):
        centres = r.uniform(-1, 1, (34, 2))
        d = np.stack([np.hypot(x - cx, y - cy) for cx, cy in centres])
        order = np.sort(d, 0)
        facet = r.uniform(-1, 1, 34)[np.argmin(d, 0)]
        crease = np.exp(-((order[1] - order[0]) / 0.03) ** 2)
        light = 0.33 * facet + 0.55 * crease * np.sign(facet) + 0.05 * patch(r, 180, 180, 8)
        out.append(light_tip(1 - smooth(ragged(r, 180, 30, 0.09), 0.74, 0.78), light))
    return out


def glitter(r):
    """Loose hexagons at all angles, a few of them flashing"""
    out = []
    x, y = grid(180)
    for _ in range(10):
        alpha, light = np.zeros_like(x), np.zeros_like(x)
        for _ in range(9):
            a, far, turn, size = r.uniform(0, 2 * np.pi), 0.86 * np.sqrt(r.random()), r.uniform(0, 2), r.uniform(0.045, 0.085)
            dx, dy = x - far * np.cos(a), y - far * np.sin(a)
            d = np.max([np.abs(dx * np.cos(turn + k * np.pi / 3) + dy * np.sin(turn + k * np.pi / 3)) for k in range(3)], 0) / size
            here = 1 - smooth(d, 0.85, 1.05)
            tone = r.choice([-0.45, -0.2, 0.0, 0.25, 0.55, 0.95], p=[0.2, 0.22, 0.2, 0.16, 0.12, 0.1])
            light = np.where(here > 0.02, tone + 0.12 * (dx - dy) / size, light)
            alpha = np.maximum(alpha, here)
        out.append(light_tip(alpha, light))
    return out


def neon(r):
    """Round glow; the Neon Tube blending mode turns it into core, color and halo"""
    x, y = grid(260)
    d = np.hypot(x, y)
    glow = 1 - np.exp(-3.0 * np.exp(-(d / 0.16) ** 2)) + 0.13 * np.exp(-(d / 0.45) ** 2)
    return grey_tip(glow * (1 - smooth(d, 0.75, 1.0)))


def stitch(r):
    """One stitch of twisted yarn"""
    x, y = grid(200, 100)
    d = box(x, y * 0.5, 0.92, 0.36, 0.34)
    twist = np.sin(x * 21 + y * 5.0)
    light = 0.24 * twist - 0.42 * (y / 0.72) ** 2 * np.sign(y) + 0.05 * patch(r, 200, 100, 6)
    return light_tip(1 - smooth(d + 0.015 * patch(r, 200, 100, 8), -0.03, 0.02), light)


def leaf(r):
    out = []
    x, y = grid(200, 120)
    for _ in range(6):
        bend = r.uniform(-0.35, 0.35)
        v = y - bend * (1 - x ** 2) * 0.8
        half = r.uniform(0.42, 0.62) * np.clip(1 - x ** 2, 0, 1) ** r.uniform(0.7, 1.1) * (1 - 0.3 * x)
        inside = 1 - smooth(np.abs(v) - half, -0.05, 0.02)
        rib = np.exp(-(v / 0.045) ** 2)
        side = np.exp(-(((x * 4.2 - np.abs(v) * 3.4) % 1 - 0.5) / 0.12) ** 2)
        light = -0.12 + 0.2 * np.sign(-v) + 0.26 * rib - 0.1 * side + 0.05 * patch(r, 200, 120, 30)
        out.append(light_tip(inside * (np.abs(x) < 0.99), light))
    return out


def tile(r):
    """Mosaic stones: hand cut, bevelled"""
    out = []
    x, y = grid(140)
    for _ in range(8):
        a, k = r.uniform(-0.09, 0.09), r.uniform(-0.07, 0.07, 4)
        u, v = x * np.cos(a) - y * np.sin(a), x * np.sin(a) + y * np.cos(a)
        sides = np.stack([u + k[0] * v, -u + k[1] * v, v + k[2] * u, -v + k[3] * u])
        d = np.max(sides, 0) - r.uniform(0.86, 0.94)
        bevel = smooth(d, -0.17, -0.1) * np.choose(np.argmax(sides, 0), [-0.3, 0.2, -0.42, 0.42])
        out.append(light_tip(1 - smooth(d, -0.02, 0.01), bevel + r.uniform(-0.1, 0.1) + 0.05 * patch(r, 140, 140, 20)))
    return out


def spray(r):
    """Paint from a can: fine mist, denser in the middle"""
    out = []
    for _ in range(6):
        x, y = grid(240)
        mist = patch(r, 240, 240, 3.2, 0.35)
        density = np.exp(-(np.hypot(x, y) / 0.5) ** 2) * (1 - smooth(np.hypot(x, y), 0.8, 1.0))
        out.append(grey_tip(smooth(mist, 2.3 - 1.9 * density, 2.9 - 1.9 * density) * (density > 0.01) + 0.2 * density ** 2))
    return out


TIPS = {f.__name__: f for f in (gouge, roller, burr, tines, reed, drops, wash_drops, pool, flat_pool, bloom, loaded, hairs,
                                oil_bristles, knife, gouache_flat, sponge, foil, glitter, neon, stitch, leaf, tile, spray)}

# ------------------------------------------------------------------ grain


def block_ink(r):
    """Ink rolled on a block and printed by hand: covers, with a sprinkle of misses"""
    a = papers.noise(r, 5, 0.45) + 0.5 * papers.noise(r, 11, 0.4) + 0.55 * papers.noise(r, 90, 0.6)
    return papers.levels(a, 0.0, 1.0)


def plank(r):
    """Side grain of a printing block, printed: long lines"""
    a = papers.noise(r, 7, 0.45, 26) + 0.6 * papers.noise(r, 16, 0.4, 20) + 0.25 * papers.noise(r, 4, 0.4) + 0.3 * papers.noise(r, 110)
    return papers.levels(a, 0.0, 1.0)


def riso(r):
    """Drum print on uncoated paper: fine speckle and faint clouds"""
    return papers.levels(papers.noise(r, 3.4, 0.4) + 0.3 * papers.noise(r, 60, 0.7), 0.0, 1.0)


def dots(r):
    return papers.levels(papers.wave(54, 54) + papers.wave(54, -54), 0.0, 1.0)


def lines(r):
    return papers.levels(papers.wave(58, 58), 0.0, 1.0)


def engraving(r):
    """Shading of an old banknote: swelling lines, then lines across, then a third set"""
    sway = 1.1 * papers.noise(r, 380, 0.4)
    line = lambda kx, ky: 0.5 + 0.5 * papers.wave(kx, ky, sway)
    a = np.maximum(np.maximum(line(38, 70), 0.72 * line(-66, 46)), 0.42 * line(80, 10))
    return papers.levels(a, 0.0, 1.0)


def stipple(r):
    """Dots that a pen would set one by one; darker tones get more and bigger ones"""
    near, _, value = papers.cells(r, 120)
    return np.clip(1.0 - 0.62 * value - 0.95 * near, 0, 1)


def cold_press(r):
    return papers.cold_press(r)


GRAINS = {f.__name__: f for f in (block_ink, plank, riso, dots, lines, engraving, stipple, cold_press)}

# --------------------------------------------------------------- settings


def screen(light, firm, middle=None):
    """Pressure decides how much of a printed pattern shows"""
    middle = (light + firm) / 2 if middle is None else middle
    return option("Texture/Strength/", 1.0, pressure=f"0,{light:g};0.5,{middle:g};1,{firm:g};")


def pattern(grain, light, firm, scale=1.0, contrast=1.0, middle=None):
    """A pattern of the tool itself, the same on every paper"""
    return dict(grain=grain, grain_mode=HARD_MIX_SOFTER, grain_scale=scale, grain_contrast=contrast,
                grip=screen(light, firm, middle), own_texture=True)


def granulation(amount):
    """Pigment that settles in the valleys of the paper, whatever paper it is"""
    return dict(grain="cold_press", grain_mode=MULTIPLY, grain_scale=0.8, grip=option("Texture/Strength/", amount))


SOFT = {"Texture/Pattern/UseSoftTexturing": True}
SMUDGE = {"SmudgeRateMode": 1, "SmudgeRateSmearAlpha": False, "SmudgeRateUseNewEngine": True, "MergedPaint": False,
          "PaintThicknessThicknessMode": 1}


def scatter(amount):
    out = option("Scatter", amount)
    out.update({"Scattering/AxisX": True, "Scattering/AxisY": True, "Scattering/Amount": float(amount)})
    return out


ROTATE = option("Rotation", 1.0, **ALONG)
TURN = option("Rotation", 1.0, **SPIN)


def size(curve, start=False, **more):
    return option("Size", 1.0, pressure=curve, **({"fade": START} if start else {}), **more)


PRINTS, LINES, SUMI, WATER, THICK, EFFECTS = ("Printmaking", "Hatch, scratch", "Ink wash", "Watercolor", "Thick paint", "Effects")


def styles():
    return [
        # Relief printing: roll ink on, then carve it away
        Tool(PRINTS, "t1", "Block ink", "rolled on, speckled like a lino print", "roller", 150, spacing=0.03, blend=PRINT,
             options=[ROTATE, option("Size", 1.0, pressure="0,0.94;1,1;", fade=START)], **pattern("block_ink", 0.44, 0.72)),
        Tool(PRINTS, "t2", "Lino cutter", "carves the ink away again", "gouge", 30, spacing=0.03, erase=True,
             options=[ROTATE, size("0,0.08;0.35,0.42;1,1;", True)]),
        Tool(PRINTS, "t3", "Woodcut ink", "shows the grain of the block", "roller", 150, spacing=0.03, blend=PRINT,
             options=[ROTATE, option("Size", 1.0, pressure="0,0.94;1,1;", fade=START)], **pattern("plank", 0.3, 0.62)),
        # Screens: transparent inks that mix where they overlap
        Tool(PRINTS, "t4", "Riso ink", "speckled spot color, layers mix", disc(60, 0.93, spacing=0.04), 60, blend="multiply", opacity=0.92,
             options=[size("0,0.4;0.5,0.8;1,1;")], **pattern("riso", 0.5, 0.72)),
        Tool(PRINTS, "t5", "Grain shader", "sandy shading, light to solid", disc(150, 0.25, spacing=0.04), 150, blend="multiply",
             **pattern("riso", 0.3, 0.85, middle=0.5)),
        Tool(PRINTS, "t6", "Dot screen", "comic dots, press for bigger ones", disc(130, 0.97, spacing=0.05), 130, blend="multiply",
             **pattern("dots", 0.27, 0.68)),
        Tool(PRINTS, "t7", "Line screen", "printed lines, press for thicker ones", disc(130, 0.97, spacing=0.05), 130, blend="multiply",
             **pattern("lines", 0.28, 0.66)),
        Tool(PRINTS, "t8", "Litho crayon", "greasy black, takes the grain of the stone", "crayon", 42, spacing=0.07, grain="coarse_tooth",
             grain_scale=0.6, grain_mode=HEIGHT_PS, grip=reach(0.075, 0.12, 0.3), options=[TURN, size("0,0.6;1,1;")]),
        Tool(PRINTS, "t9", "Drypoint", "needle in copper, one side of the line is furry", "burr", 26, spacing=0.05,
             options=[ROTATE, size("0,0.3;1,1;"), option("Opacity", 1.0, pressure="0,0.45;0.6,1;1,1;")]),

        # Drawing in lines and dots
        Tool(LINES, "u1", "Engraver", "shades in lines, press for crosshatching", disc(110, 0.9, spacing=0.05), 110,
             **pattern("engraving", 0.2, 0.62)),
        Tool(LINES, "u2", "Stippler", "shades in ink dots, press for more", disc(110, 0.7, spacing=0.05), 110,
             **pattern("stipple", 0.13, 0.6)),
        Tool(LINES, "u3", "Scratch knife", "fine sharp cuts; use white on black", disc(9, 0.86, spacing=0.04), 9,
             options=[size("0,0.06;0.5,0.45;1,1;", True)]),
        Tool(LINES, "u4", "Multi-needle", "seven scratches at once", "tines", 56, spacing=0.03,
             options=[ROTATE, size("0,0.75;1,1;")]),
        Tool(LINES, "u5", "Reed pen", "blunt cut reed, runs dry", "reed", 24, spacing=0.05, angle=35, grain="fine_tooth", grain_scale=1.1,
             grain_mode=LINEAR_HEIGHT_PS, grip=option("Texture/Strength/", 1.0, pressure="0,0.13;0.5,0.24;1,0.5;", speed="0,1;0.5,0.8;1,0.4;"),
             options=[size("0,0.5;1,1;")]),
        Tool(LINES, "u6", "Ink splatter", "flicked drops", "drops", 170, spacing=0.55,
             options=[TURN, scatter(0.55), option("Size", 1.0, pressure="0,0.35;1,1;", fuzzy="0,0.45;1,1;")]),
        Tool(LINES, "u7", "Spider web", "threads join lines that come close", disc(150, 0.9, spacing=0.1), 150, engine="sketchbrush",
             mode=BUILD_UP, opacity=0.6, options=[size("0,0.5;1,1;"), option("Line width", 1.0), option("Offset scale", 1.0), option("Density", 1.0)],
             extra={"Sketch/lineWidth": 1, "Sketch/offset": 30.0, "Sketch/probability": 0.8, "Sketch/simpleMode": True, "Sketch/makeConnection": True,
                    "Sketch/magnetify": True, "Sketch/randomRGB": False, "Sketch/randomOpacity": False, "Sketch/distanceDensity": True,
                    "Sketch/distanceOpacity": False, "Sketch/antiAliasing": True}),

        Tool(SUMI, "v1", "Sumi brush", "wet ink, hairline to broad", "soft_brush", 80, spacing=0.03, blend=INK_WASH,
             options=[size("0,0.05;0.4,0.35;1,1;", True), ROTATE]),
        Tool(SUMI, "v2", "Dry sumi", "split hairs, flying white", "hairs", 110, spacing=0.02, grain="coarse_tooth", grain_scale=0.8,
             grain_mode=LINEAR_HEIGHT_PS, grip=reach(0.09, 0.15, 0.4), grain_contrast=0.7,
             options=[size("0,0.35;0.5,0.75;1,1;", True), ROTATE]),
        Tool(SUMI, "v3", "Half-loaded", "dark on one side, water on the other", "loaded", 120, spacing=0.02, own_texture=True, blend="multiply",
             options=[size("0,0.35;0.5,0.75;1,1;", True), ROTATE]),
        Tool(SUMI, "v4", "Pale wash", "thin gray layers for distance and mist", "bloom", 170, spacing=0.04, blend="multiply", opacity=0.2,
             options=[size("0,0.4;1,1;"), TURN]),

        # Watercolor: transparent, and it dries with a darker edge
        Tool(WATER, "w1", "Round water brush", "dries with a dark edge", "pool", 70, spacing=0.04, blend=WATERCOLOR,
             options=[size("0,0.12;0.4,0.5;1,1;")], extra=SOFT, **granulation(0.2)),
        Tool(WATER, "w2", "Flat wash", "wide even strokes with an edge", "flat_pool", 170, spacing=0.03, blend=WATERCOLOR,
             options=[ROTATE, option("Size", 1.0, pressure="0,0.9;1,1;", fade=START)], extra=SOFT, **granulation(0.22)),
        Tool(WATER, "w3", "Granulating", "heavy pigment settles in the paper", "pool", 120, spacing=0.04, blend=WATERCOLOR,
             options=[size("0,0.3;0.5,0.7;1,1;")], extra=SOFT, **granulation(0.62)),
        Tool(WATER, "w4", "Wet-in-wet", "spreads softly, no hard edge", "bloom", 170, spacing=0.05, blend="multiply", opacity=0.5,
             options=[size("0,0.3;0.5,0.7;1,1;"), TURN], extra=SOFT, **granulation(0.3)),
        Tool(WATER, "w5", "Dry watercolor", "breaks up over rough paper", "pool", 100, spacing=0.05, blend=WATERCOLOR, grain="cold_press",
             grain_mode=HARD_MIX_SOFTER, grain_scale=0.8, grip=screen(0.36, 0.95, 0.52), options=[size("0,0.4;0.5,0.8;1,1;")]),
        Tool(WATER, "w6", "Water drops", "splashes, each dries with a rim", "wash_drops", 190, spacing=0.6, blend=WATERCOLOR,
             options=[TURN, scatter(0.6), option("Size", 1.0, pressure="0,0.35;1,1;", fuzzy="0,0.4;1,1;")]),

        # Thick paint: mixes on the canvas, and light falls on its relief
        Tool(THICK, "x1", "Heavy oil", "bristle marks in thick paint, mixes", "oil_bristles", 90, spacing=0.03, engine="colorsmudge", mode=BUILD_UP,
             own_texture=True, options=[ROTATE, size("0,0.55;1,1;", True), option("SmudgeRate", 0.78),
                                        option("ColorRate", 0.62, pressure="0,0.35;1,1;"), option("PaintThickness", 1.0)], extra=SMUDGE),
        Tool(THICK, "x2", "Palette knife", "spreads and scrapes, sharp ridges", "knife", 130, spacing=0.02, engine="colorsmudge", mode=BUILD_UP,
             own_texture=True, options=[option("Rotation", 1.0, **ALONG), size("0,0.8;1,1;"), option("SmudgeRate", 0.93),
                                        option("ColorRate", 0.3, pressure="0,0;0.3,0.25;1,1;"), option("PaintThickness", 1.0)], extra=SMUDGE),
        Tool(THICK, "x3", "Flat gouache", "matte and covering, crisp edge", "gouache_flat", 80, spacing=0.03, own_texture=True, blend=PRINT,
             options=[ROTATE, option("Size", 1.0, pressure="0,0.5;0.5,0.9;1,1;", fade=START)]),
        Tool(THICK, "x4", "Scumble", "dry bristles over the canvas", "hairs", 150, spacing=0.02, grain="coarse_tooth", grain_scale=1.2,
             grain_mode=HARD_MIX_SOFTER, grip=screen(0.4, 0.85, 0.56),
             options=[ROTATE, size("0,0.7;1,1;", True), option("v", 0.06, fuzzystroke=LINEAR)]),
        Tool(THICK, "x5", "Sponge", "dab it for foliage, stone and rust", "sponge", 150, spacing=0.4, own_texture=True,
             options=[TURN, option("Opacity", 1.0, pressure="0,0.35;0.6,1;1,1;"), scatter(0.15), option("v", 0.1, fuzzy=LINEAR)]),

        Tool(EFFECTS, "y1", "Metal leaf", "torn foil; try gold, copper, silver", "foil", 80, spacing=0.34, own_texture=True,
             options=[TURN, scatter(0.12), size("0,0.5;1,1;")]),
        Tool(EFFECTS, "y2", "Glitter", "loose flakes that flash", "glitter", 120, spacing=0.3, own_texture=True,
             options=[TURN, scatter(0.4), size("0,0.6;1,1;"), option("h", 0.03, fuzzy=LINEAR)]),
        Tool(EFFECTS, "y3", "Neon tube", "white core and glow; use it on dark", "neon", 130, spacing=0.04, own_texture=True, blend=NEON),
        Tool(EFFECTS, "y4", "Embroidery", "one stitch after the other", "stitch", 46, spacing=1.06, own_texture=True, options=[ROTATE]),
        Tool(EFFECTS, "y5", "Leaves", "scattered, each a little different", "leaf", 70, spacing=0.42, own_texture=True,
             options=[TURN, scatter(0.8), option("Size", 1.0, pressure="0,0.4;1,1;", fuzzy="0,0.55;1,1;"),
                      option("h", 0.05, fuzzy=LINEAR), option("v", 0.22, fuzzy=LINEAR)]),
        Tool(EFFECTS, "y6", "Mosaic", "a row of cut stones", "tile", 44, spacing=1.02, own_texture=True,
             options=[ROTATE, option("h", 0.03, fuzzy=LINEAR), option("v", 0.26, fuzzy=LINEAR), option("s", 0.14, fuzzy=LINEAR)]),
        Tool(EFFECTS, "y7", "Spray can", "speckled mist, builds up", "spray", 190, spacing=0.1, mode=WASH, own_texture=True,
             options=[TURN, option("Opacity", 1.0, pressure="0,0.15;1,1;"), scatter(0.05)]),
    ]


# Recipes from the drawing tools. The names must differ: the pictures do too.
TIPS.update(soft_brush=base.ink_brush, crayon=base.wax)
GRAINS.update(fine_tooth=base.pencil_grain, coarse_tooth=base.crayon_grain)


def build():
    return base.build(TIPS, GRAINS, styles(), seed=9000)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("bundle", nargs="?", default=BUNDLE)
    a = p.parse_args()
    files, made = build()
    base.write_bundle(a.bundle, files, made, "Krita Studio art styles", "studio_round_water_brush",
                      "Printmaking, hatching, ink wash, watercolor, thick paint and effects.")
    print(f"{len(made)} tools, {os.path.getsize(a.bundle) // 1024} KB")


if __name__ == "__main__":
    main()
