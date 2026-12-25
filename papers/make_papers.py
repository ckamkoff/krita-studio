#!/usr/bin/env python3
"""Generate the Krita Studio paper library.

Every paper is a 1024x1024 seamless grey height map: white is a high point of
the paper that catches dry media first, black is a valley. They are computed
from noise, not scanned, so there is nothing to license; the results are
released as CC0. Output is deterministic.

    python3 papers/make_papers.py [output-dir]

Needs numpy and Pillow.
"""
import os
import sys

import numpy as np
from PIL import Image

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


PAPERS = [
    ("01-bristol-smooth", bristol),
    ("02-hot-press-watercolor", hot_press),
    ("03-cartridge-sketch", cartridge),
    ("04-cold-press-watercolor", cold_press),
    ("05-rough-watercolor", rough),
    ("06-laid-charcoal", laid),
    ("07-sanded-pastel", sanded),
    ("08-newsprint", newsprint),
    ("09-washi", washi),
    ("10-recycled", recycled),
    ("11-fine-linen", linen),
    ("12-cotton-canvas", cotton_canvas),
]


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "../studio-src/krita/data/studio_papers")
    os.makedirs(out, exist_ok=True)
    for seed, (name, make) in enumerate(PAPERS, 1):
        a = make(np.random.default_rng(seed * 1009))
        seam = np.abs(a[0] - a[-1]).mean() / np.abs(np.diff(a, axis=0)).mean()
        side = np.abs(a[:, 0] - a[:, -1]).mean() / np.abs(np.diff(a, axis=1)).mean()
        path = os.path.join(out, name + ".png")
        Image.fromarray((a * 255 + 0.5).astype(np.uint8)).save(path, optimize=True)
        print(f"{name:28} mean {a.mean():.2f}  seam {seam:.2f}/{side:.2f}  {os.path.getsize(path) // 1024} KB")


if __name__ == "__main__":
    main()
