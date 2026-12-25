#!/usr/bin/env python3
"""Generate the Krita Studio paper library.

Every paper is a 1024x1024 seamless grey height map: white is a high point of
the paper that catches dry media first, black is a valley. They are computed
from noise, not scanned, so there is nothing to license; the results are
released as CC0. Output is deterministic.

    python3 papers/make_papers.py [output-dir [part of a name ...]]

The number in front of a name is only for the order. The seed is the place in
the list, so add new papers at the end.

Needs numpy and Pillow.
"""
import os
import sys

import numpy as np
from PIL import Image, PngImagePlugin

N = 1024
FY, FX = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.fftfreq(N) * N, indexing="ij")
Y, X = np.meshgrid(np.arange(N), np.arange(N), indexing="ij")
WRAP = 2 * np.pi / N


def unit(a):
    return (a - a.mean()) / a.std()


def noise(rng, wavelength, width=0.35, stretch=1.0, angle=0.0):
    """Seamless band noise. `wavelength` in pixels, `width` in octaves,
    `stretch` > 1 makes the grain longer along `angle`."""
    c, s = np.cos(angle), np.sin(angle)
    along, across = FX * c + FY * s, -FX * s + FY * c
    f = np.hypot(along * stretch, across)
    f[0, 0] = 1e-9
    band = np.exp(-0.5 * (np.log2(f * wavelength / N) / width) ** 2)
    band[0, 0] = 0
    return unit(np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * band).real)


def blur(a, sigma):
    g = np.exp(-2 * (np.pi * sigma / N) ** 2 * (FX ** 2 + FY ** 2))
    return np.fft.ifft2(np.fft.fft2(a) * g).real


def fibres(rng, count, length, width, curl, angle=None, spread=np.pi):
    """Seamless layer of curved fibres, 0..1."""
    out = np.zeros((N, N))
    for _ in range(count):
        steps = int(length * rng.uniform(0.4, 1.4))
        a = rng.uniform(0, 2 * np.pi) if angle is None else angle + rng.normal(0, spread)
        heading = a + np.cumsum(rng.normal(0, curl, steps)) + np.linspace(0, rng.normal(0, 0.8), steps)
        x = (rng.uniform(0, N) + np.cumsum(np.cos(heading))).astype(int) % N
        y = (rng.uniform(0, N) + np.cumsum(np.sin(heading))).astype(int) % N
        taper = np.sin(np.linspace(0, np.pi, steps)) ** 0.5
        out[y, x] = np.maximum(out[y, x], taper * rng.uniform(0.4, 1.0))
    out = blur(out, width)
    return out / out.max()


def levels(a, low, high):
    """Map to grey so that the middle 98% of heights fill low..high."""
    lo, hi = np.percentile(a, [1, 99])
    a = np.clip((a - lo) / (hi - lo), 0, 1)
    return low + a * (high - low)


def dimples(a, amount):
    """Flatten the tops and deepen the pits, like felt-pressed paper."""
    return np.where(a > 0, a * (1 - amount), a * (1 + amount))


def bristol(r):
    return levels(noise(r, 5, 0.6) + 0.5 * noise(r, 60, 0.6), 0.36, 0.64)


def hot_press(r):
    return levels(noise(r, 7, 0.6) + 0.6 * noise(r, 18, 0.5) + 0.4 * noise(r, 70), 0.25, 0.75)


def cartridge(r):
    return levels(noise(r, 5.5, 0.45) + 0.7 * noise(r, 10, 0.4) + 0.25 * noise(r, 90), 0.08, 0.92)


def cold_press(r):
    a = noise(r, 19, 0.32) + 0.55 * noise(r, 11, 0.35, 1.5, 0.6) + 0.22 * noise(r, 4, 0.4)
    return levels(dimples(a, 0.3) + 0.25 * noise(r, 120), 0.03, 0.97)


def rough(r):
    a = noise(r, 42, 0.32) + 0.6 * noise(r, 22, 0.35, 1.4, -0.5) + 0.28 * noise(r, 7, 0.5)
    return levels(dimples(a, 0.35) + 0.2 * noise(r, 200), 0.0, 1.0)


def laid(r):
    sway = 1.3 * noise(r, 220, 0.5)
    ribs = np.cos(WRAP * 128 * (Y + sway))
    chains = np.exp(-(((X + 1.5 * sway) % 128 - 64) / 2.6) ** 2)
    a = ribs * (0.8 + 0.25 * noise(r, 50)) - 0.8 * chains + 0.55 * noise(r, 6, 0.5, 2) + 0.35 * noise(r, 14)
    return levels(a, 0.05, 0.95)


def weave(r, threads, irregular, fuzz):
    k = WRAP * threads / 2
    wx = X + irregular * noise(r, 130, 0.5, 5, np.pi / 2) + 0.35 * irregular * noise(r, 24, 0.4)
    wy = Y + irregular * noise(r, 130, 0.5, 5, 0) + 0.35 * irregular * noise(r, 24, 0.4)
    warp = np.abs(np.sin(k * wx)) ** 0.7
    weft = np.abs(np.sin(k * wy)) ** 0.7
    over = np.tanh(2.5 * np.sin(k * wx) * np.sin(k * wy))
    a = np.where(over > 0, warp * (0.55 + 0.45 * np.abs(over)), weft * (0.55 + 0.45 * np.abs(over)))
    tint = 0.1 * noise(r, 40, 0.5, 8, np.pi / 2) * (over > 0) + 0.1 * noise(r, 40, 0.5, 8, 0) * (over <= 0)
    return a + tint + fuzz * noise(r, 4, 0.5)


def linen(r):
    return levels(weave(r, 128, 1.6, 0.09), 0.04, 0.96)


def cotton_canvas(r):
    return levels(weave(r, 64, 2.2, 0.08), 0.0, 1.0)


def washi(r):
    long = fibres(r, 260, 420, 1.5, 0.018)
    fine = fibres(r, 1500, 120, 0.9, 0.04)
    a = 1.6 * long + 0.9 * fine + 0.16 * noise(r, 9, 0.5) + 0.12 * noise(r, 45)
    return levels(a, 0.12, 0.95)


def recycled(r):
    f = fibres(r, 2600, 45, 1.0, 0.08)
    pits = np.clip(noise(r, 26, 0.4) - 1.7, 0, None)
    a = 0.9 * f + 0.28 * noise(r, 8, 0.5) + 0.2 * noise(r, 30) - 0.7 * pits
    return levels(a, 0.05, 0.93)


def sanded(r):
    grit = np.maximum(noise(r, 4.2, 0.3), noise(r, 5.5, 0.3))
    return levels(np.sign(grit) * np.abs(grit) ** 1.2 + 0.25 * noise(r, 40), 0.0, 1.0)


def newsprint(r):
    f = fibres(r, 4000, 60, 0.9, 0.03, 0.0, 0.35)
    return levels(f + 0.22 * noise(r, 5, 0.5, 2.5) + 0.12 * noise(r, 60, 0.5, 2), 0.18, 0.86)


def cells(rng, count):
    """Seamless irregular cells: distance to the nearest and to the second
    nearest centre, both in units of the cell size, and a random value per cell"""
    size = N / count
    jitter = rng.random((count, count, 2)) * 0.8 + 0.1
    value = rng.random((count, count))
    cy, cx = (Y / size).astype(int), (X / size).astype(int)
    near = np.full((N, N), 9.0)
    second = np.full((N, N), 9.0)
    which = np.zeros((N, N))
    for dy in range(-2, 3):
        for dx in range(-2, 3):
            iy, ix = cy + dy, cx + dx
            j = jitter[iy % count, ix % count]
            d = np.hypot(iy + j[..., 0] - Y / size, ix + j[..., 1] - X / size)
            closer = d < near
            second = np.where(closer, near, np.minimum(second, d))
            which = np.where(closer, value[iy % count, ix % count], which)
            near = np.where(closer, d, near)
    return near, second, which


def warp(a, dx, dy):
    """Shift every point of a seamless image by dx, dy pixels, between pixels too"""
    x, y = X + dx, Y + dy
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - x0, y - y0
    at = lambda i, j: a[i % N, j % N]
    return ((at(y0, x0) * (1 - fx) + at(y0, x0 + 1) * fx) * (1 - fy)
            + (at(y0 + 1, x0) * (1 - fx) + at(y0 + 1, x0 + 1) * fx) * fy)


# Boards for illustration and printing. Their relief is a shading pattern: a
# pencil or crayon turns pressure into bigger dots or denser lines.


def stipple_board(r):
    near, _, value = cells(r, 104)
    return levels(np.clip(1 - near * (1.05 + 0.5 * value), 0, 1) + 0.05 * noise(r, 5), 0.0, 1.0)


def wave(kx, ky, phase=0.0):
    return np.cos(WRAP * (kx * X + ky * Y) + phase)


def halftone_dots(r):
    return levels(wave(72, 72) + wave(72, -72) + 0.05 * noise(r, 4), 0.0, 1.0)


def halftone_lines(r):
    return levels(wave(30, 88, 0.35 * noise(r, 160)) + 0.12 * noise(r, 5), 0.0, 1.0)


def crosshatch_board(r):
    """Light pressure finds the first set of lines, more pressure the next ones"""
    sway = 0.5 * noise(r, 150)
    line = lambda kx, ky: np.clip(wave(kx, ky, sway), 0, 1) ** 0.8
    a = np.maximum(np.maximum(line(66, 66), 0.66 * line(66, -66)), 0.4 * line(0, 92))
    return levels(a + 0.04 * noise(r, 5), 0.0, 1.0)


def mezzotint(r):
    burr = sum(np.maximum(noise(r, 7, 0.35, 3.5, a), 0) for a in (0.4, 1.2, 2.0, 2.8))
    return levels(burr + 0.35 * noise(r, 4, 0.4), 0.0, 1.0)


def litho_stone(r):
    a = -np.abs(noise(r, 9, 0.3)) + 0.45 * noise(r, 4, 0.35) + 0.12 * noise(r, 140)
    return levels(a, 0.02, 0.98)


# Sheets with a character, and a colour, of their own


def kraft(r):
    a = 0.8 * fibres(r, 1800, 70, 1.1, 0.03, 0.0, 0.5) + 0.12 * noise(r, 5, 0.5, 2) + 0.2 * noise(r, 40, 0.5, 3)
    return levels(a, 0.25, 0.8)


def corrugated(r):
    ribs = 0.5 + 0.5 * np.cos(WRAP * 32 * (Y + 1.2 * noise(r, 300, 0.4)))
    return levels(ribs ** 0.7 + 0.35 * fibres(r, 1500, 60, 1.1, 0.03) + 0.07 * noise(r, 6), 0.0, 1.0)


def black_cotton(r):
    a = noise(r, 7, 0.4) + 0.7 * noise(r, 15, 0.4) + 1.2 * fibres(r, 1600, 45, 0.9, 0.09)
    return levels(dimples(a, 0.2), 0.02, 0.98)


def honeycomb(r):
    """The machine pattern on one side of classic pastel paper"""
    k = 58
    a = wave(k, 0, 0.5 * noise(r, 120)) + wave(k / 2, 50, 0.5 * noise(r, 120)) + wave(-k / 2, 50, 0.5 * noise(r, 120))
    return levels(-np.abs(a - 1.6) + 0.45 * noise(r, 7, 0.5), 0.02, 0.98)


def blueprint(r):
    return levels(0.9 * noise(r, 5, 0.5) + 0.8 * noise(r, 12, 0.4, 3) + 0.3 * noise(r, 90), 0.15, 0.85)


def slate(r):
    scratches = fibres(r, 130, 260, 0.8, 0.004, 0.3, 0.5)
    return levels(noise(r, 5, 0.45) + 0.6 * noise(r, 11, 0.4) + 0.3 * noise(r, 70) - 1.6 * scratches, 0.08, 0.95)


def parchment(r):
    near, _, value = cells(r, 74)
    pores = np.exp(-(near / 0.2) ** 2) * (value > 0.35)
    veins = -np.abs(noise(r, 190, 0.35))
    a = 0.5 * noise(r, 12, 0.5) + 0.25 * noise(r, 5) + 0.7 * noise(r, 120) + 0.5 * veins - 1.9 * pores
    return levels(a, 0.08, 0.92)


def papyrus(r):
    """Strips of reed, one layer across and one along"""
    sway = lambda: 2.5 * noise(r, 260, 0.4)
    def strips(axis, count, angle):
        t = (axis + sway()) % N / N * count
        edge = np.exp(-((t % 1 - 0.5) / 0.47) ** 24)
        return 0.6 * edge + 0.36 * noise(r, 6, 0.5, 16, angle) + 0.22 * noise(r, 20, 0.5, 14, angle)
    return levels(strips(Y, 14, 0.0) + 0.55 * strips(X, 13, np.pi / 2), 0.03, 0.97)


def bark(r):
    swirl = [noise(r, 200, 0.4), noise(r, 200, 0.4)]
    a = 0.8 * noise(r, 7, 0.45, 9, 0.2) + 0.7 * noise(r, 17, 0.45, 8, 0.2) + 1.4 * fibres(r, 500, 260, 1.5, 0.01, 0.2, 0.2)
    return levels(warp(a, 26 * swirl[0], 26 * swirl[1]) + 0.2 * noise(r, 5), 0.0, 1.0)


def wood(r):
    """A plank cut along the grain, with a few knots"""
    push = np.zeros((N, N))
    ring = np.zeros((N, N))
    for _ in range(3):
        cx, cy, size = r.uniform(0, N), r.uniform(0, N), r.uniform(26, 44)
        dx, dy = (X - cx + N / 2) % N - N / 2, (Y - cy + N / 2) % N - N / 2
        d = np.hypot(dx / 2.4, dy) / size
        push += np.sign(dy) * size * 0.75 * np.exp(-d ** 2 / 2)
        ring += np.exp(-d ** 2 * 1.6)
    year = np.cos(WRAP * 27 * (Y - push) + 2.2 * noise(r, 300, 0.4, 3) + 0.5 * noise(r, 70, 0.4, 5))
    year = np.sign(year) * np.abs(year) ** 0.6
    pores = np.clip(noise(r, 4.5, 0.35, 14) - 0.9, 0, None)
    return levels(0.8 * year + 0.28 * noise(r, 8, 0.5, 10) - 0.5 * pores - 0.8 * ring, 0.0, 1.0)


def silk(r):
    a = weave(r, 200, 0.8, 0.05)
    slubs = np.maximum(noise(r, 9, 0.35, 28) - 1.1, 0)
    return levels(a + 0.4 * slubs + 0.1 * noise(r, 60), 0.12, 0.95)


def burlap(r):
    """Thick loose threads with holes between them"""
    k = WRAP * 26
    wx = X + 3 * noise(r, 160, 0.5, 5, np.pi / 2) + 0.8 * noise(r, 24, 0.4)
    wy = Y + 3 * noise(r, 160, 0.5, 5, 0) + 0.8 * noise(r, 24, 0.4)
    thread = lambda t, swell: np.sqrt(np.clip(np.cos(k * t) + 0.35 + 0.3 * swell, 0, None))
    over = np.tanh(1.5 * np.sin(k * wx / 2 + 0.8) * np.sin(k * wy / 2 + 0.8))
    warp_, weft = thread(wx, noise(r, 70, 0.5, 4, np.pi / 2)), thread(wy, noise(r, 70, 0.5, 4, 0))
    a = np.maximum(warp_ * (1 + 0.3 * over), weft * (1 - 0.3 * over))
    twist = 0.1 * noise(r, 6, 0.4, 4, 0.8)
    return levels(a + twist * (a > 0.3) + 0.35 * fibres(r, 400, 50, 0.8, 0.05), 0.0, 1.0)


def gesso(r):
    """Primer put on with a wide bristle brush, second coat across the first"""
    def coat(angle):
        a = noise(r, 9, 0.5, 34, angle) + 0.7 * noise(r, 22, 0.5, 26, angle) + 0.4 * noise(r, 4.5, 0.4, 20, angle)
        return warp(a, 7 * noise(r, 240), 7 * noise(r, 240))
    second = coat(0.12)
    return levels(np.maximum(second, 0.75 * coat(1.5) - 0.2) + 0.1 * noise(r, 5), 0.02, 1.0)


def plaster(r):
    near, second, _ = cells(r, 5)
    sway = 14 * noise(r, 60, 0.6)
    cracks = np.exp(-(warp(second - near, sway, np.roll(sway, 300, 0)) / 0.013) ** 2) * (noise(r, 300) > -0.2)
    pits = np.clip(noise(r, 13, 0.4) - 1.6, 0, None)
    a = 0.55 * noise(r, 6, 0.5) + 0.5 * noise(r, 40, 0.5, 3, 0.7) + 0.5 * noise(r, 110) - 1.8 * pits - 2.6 * blur(cracks, 0.6)
    return levels(a, 0.02, 0.96)


def crumpled(r):
    """Paper that was balled up and flattened again: flat facets with sharp folds"""
    a = 0
    for count, weight in ((4, 1.0), (7, 0.7), (12, 0.42)):
        near, second, value = cells(r, count)
        a = a + weight * (np.exp(-((second - near) / 0.05) ** 2) * (value - 0.35) * 2.2 + 0.7 * (second - near) * (value - 0.5))
    return levels(a + 0.09 * noise(r, 5, 0.5) + 0.08 * noise(r, 12), 0.0, 1.0)


def craquelure(r):
    """The cracked skin of an old oil painting"""
    a = 0.16 * noise(r, 6, 0.5) + 0.2 * noise(r, 80)
    sway = 5 * noise(r, 45, 0.6)
    for count, width, depth in ((17, 0.055, 1.6), (38, 0.06, 0.7)):
        near, second, _ = cells(r, count)
        gap = warp(second - near, sway, np.roll(sway, 400, 1))
        a = a - depth * np.exp(-(gap / width) ** 2) + 0.25 * np.clip(gap, 0, 0.5)
    return levels(a, 0.0, 0.9)


PAPERS = [
    ("01-bristol-smooth", bristol, "#fbfaf7"),
    ("02-hot-press-watercolor", hot_press, "#faf7ef"),
    ("03-cartridge-sketch", cartridge, "#f6f1e4"),
    ("04-cold-press-watercolor", cold_press, "#faf6ec"),
    ("05-rough-watercolor", rough, "#f8f3e7"),
    ("06-laid-charcoal", laid, "#ece4d2"),
    ("07-sanded-pastel", sanded, "#cdbb98"),
    ("08-newsprint", newsprint, "#d8d1c0"),
    ("09-washi", washi, "#f2ebda"),
    ("10-recycled", recycled, "#cdc2ae"),
    ("11-fine-linen", linen, "#e8dfca"),
    ("12-cotton-canvas", cotton_canvas, "#efe7d6"),
    ("13-stipple-board", stipple_board, "#f7f3e8"),
    ("14-halftone-dot-board", halftone_dots, "#f5efe0"),
    ("15-halftone-line-board", halftone_lines, "#f5efe0"),
    ("16-crosshatch-board", crosshatch_board, "#f5efe0"),
    ("17-mezzotint-plate", mezzotint, "#efe6d3"),
    ("18-litho-stone", litho_stone, "#d9d0b9"),
    ("19-kraft", kraft, "#c39f73"),
    ("20-corrugated-cardboard", corrugated, "#bd9566"),
    ("21-black-cotton", black_cotton, "#212124"),
    ("22-honeycomb-pastel", honeycomb, "#94a0a6"),
    ("23-blueprint", blueprint, "#24507c"),
    ("24-slate-chalkboard", slate, "#323e3a"),
    ("25-parchment", parchment, "#e7d7b1"),
    ("26-papyrus", papyrus, "#d2b57d"),
    ("27-bark-paper", bark, "#a97f55"),
    ("28-wood-plank", wood, "#d5b383"),
    ("29-raw-silk", silk, "#ece1c9"),
    ("30-burlap", burlap, "#b99b6d"),
    ("31-brushed-gesso", gesso, "#f3f0e9"),
    ("32-plaster-wall", plaster, "#e5dccd"),
    ("33-crumpled-paper", crumpled, "#efe8da"),
    ("34-cracked-varnish", craquelure, "#dcc698"),
]


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "../studio-src/krita/data/studio_papers")
    only = sys.argv[2:]
    os.makedirs(out, exist_ok=True)
    for seed, (name, make, color) in enumerate(PAPERS, 1):
        if only and not any(o in name for o in only):
            continue
        a = make(np.random.default_rng(seed * 1009))
        seam = np.abs(a[0] - a[-1]).mean() / np.abs(np.diff(a, axis=0)).mean()
        side = np.abs(a[:, 0] - a[:, -1]).mean() / np.abs(np.diff(a, axis=1)).mean()
        path = os.path.join(out, name + ".png")
        text = PngImagePlugin.PngInfo()
        text.add_text("studio-color", color)  # read by KisStudioPaper::color()
        Image.fromarray((a * 255 + 0.5).astype(np.uint8)).save(path, optimize=True, pnginfo=text)
        print(f"{name:28} mean {a.mean():.2f}  seam {seam:.2f}/{side:.2f}  {os.path.getsize(path) // 1024} KB")


if __name__ == "__main__":
    main()
