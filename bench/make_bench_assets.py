#!/usr/bin/env python3
"""Generate the fixed Krita Studio benchmark documents.

Outputs (in --out, default bench/out):
  bench-8k-50layers.ora   7680x4320, 50 paint layers + background, OpenRaster
                          (Krita opens .ora natively). Each layer covers part
                          of the canvas with smooth shapes and some grain, so
                          Krita has to allocate real tiles on every layer.
  anim-200/frame_0001.png .. frame_0200.png
                          1920x1080 frames for File > Import Animation Frames.
  bench-manifest.txt      sizes, seeds and SHA-256 of every file, so later runs
                          can prove they used the identical set.

Deterministic: the same --seed always gives byte-identical files.
Needs: Python 3.9+, Pillow, numpy  (pip install pillow numpy)
Usage: python3 bench/make_bench_assets.py [--out DIR] [--small]
       --small makes a 1/4-size set for a quick check of the script itself.
"""
import argparse
import hashlib
import io
import os
import zipfile

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


def layer_image(w, h, rng, idx):
    """One RGBA layer: a few soft coloured shapes plus a grain patch."""
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    for _ in range(6):
        cx, cy = rng.integers(0, w), rng.integers(0, h)
        rx, ry = rng.integers(w // 20, w // 6), rng.integers(h // 20, h // 6)
        colour = tuple(int(c) for c in rng.integers(0, 256, 3)) + (int(rng.integers(90, 230)),)
        draw.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=colour)
    img = img.filter(ImageFilter.GaussianBlur(radius=max(2, w // 400)))
    # Grain patch: incompressible pixels, like a textured brush area.
    pw, ph = w // 8, h // 8
    px, py = int(rng.integers(0, w - pw)), int(rng.integers(0, h - ph))
    noise = rng.integers(0, 256, (ph, pw, 4), dtype=np.uint8)
    noise[..., 3] = 160
    img.paste(Image.fromarray(noise, "RGBA"), (px, py))
    return img


def png_bytes(img):
    buf = io.BytesIO()
    img.save(buf, "PNG", compress_level=6)
    return buf.getvalue()


FIXED_TIME = (2026, 12, 8, 0, 0, 0)  # fixed zip timestamps keep output byte-identical


def add(z, name, data):
    zi = zipfile.ZipInfo(name, date_time=FIXED_TIME)
    zi.compress_type = zipfile.ZIP_STORED  # PNGs are already compressed
    z.writestr(zi, data)


def make_ora(path, w, h, layers, seed):
    rng = np.random.default_rng(seed)
    stack = [f'<?xml version="1.0" encoding="UTF-8"?>\n<image version="0.0.5" w="{w}" h="{h}" xres="300" yres="300">\n<stack>']
    with zipfile.ZipFile(path, "w") as z:
        # OpenRaster spec: "mimetype" first and stored uncompressed.
        add(z, "mimetype", "image/openraster")
        merged = Image.new("RGBA", (w, h), (245, 240, 230, 255))
        # Topmost layer is listed first in stack.xml.
        names = []
        for i in range(layers):
            img = layer_image(w, h, rng, i)
            name = f"data/layer{i + 1:03d}.png"
            add(z, name, png_bytes(img))
            merged.alpha_composite(img)
            names.append((f"Layer {i + 1}", name))
            print(f"  layer {i + 1}/{layers}", end="\r", flush=True)
        bg = Image.new("RGBA", (w, h), (245, 240, 230, 255))
        add(z, "data/background.png", png_bytes(bg))
        for title, name in reversed(names):
            stack.append(f'<layer name="{title}" src="{name}" x="0" y="0" opacity="1.0" visibility="visible" composite-op="svg:src-over"/>')
        stack.append('<layer name="Background" src="data/background.png" x="0" y="0" opacity="1.0" visibility="visible" composite-op="svg:src-over"/>')
        stack.append("</stack>\n</image>\n")
        add(z, "stack.xml", "\n".join(stack))
        add(z, "mergedimage.png", png_bytes(merged.convert("RGB")))
        thumb = merged.convert("RGB")
        thumb.thumbnail((256, 256))
        add(z, "Thumbnails/thumbnail.png", png_bytes(thumb))
    print()


def make_animation(folder, w, h, frames, seed):
    os.makedirs(folder, exist_ok=True)
    rng = np.random.default_rng(seed)
    # Static textured background so frames are not trivially compressible.
    bg = Image.fromarray(rng.integers(150, 220, (h, w, 3), dtype=np.uint8), "RGB")
    bg = bg.filter(ImageFilter.GaussianBlur(radius=3))
    for f in range(frames):
        img = bg.copy()
        d = ImageDraw.Draw(img)
        t = f / frames
        x = int(w * 0.1 + w * 0.8 * t)
        y = int(h * 0.5 + h * 0.3 * np.sin(t * 4 * np.pi))
        r = h // 10
        d.ellipse([x - r, y - r, x + r, y + r], fill=(200, 60, 40))
        d.line([(0, h - 1 - f * h // frames), (w, f * h // frames)], fill=(30, 30, 90), width=8)
        img.save(os.path.join(folder, f"frame_{f + 1:04d}.png"), compress_level=6)
        print(f"  frame {f + 1}/{frames}", end="\r", flush=True)
    print()


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "out"))
    ap.add_argument("--seed", type=int, default=20261208)
    ap.add_argument("--small", action="store_true", help="quarter-size quick check")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    div = 4 if a.small else 1
    ow, oh, layers = 7680 // div, 4320 // div, 50
    aw, ah, frames = 1920 // div, 1080 // div, 200

    ora = os.path.join(a.out, "bench-8k-50layers.ora" if not a.small else "bench-small-50layers.ora")
    print(f"OpenRaster {ow}x{oh}, {layers} layers -> {ora}")
    make_ora(ora, ow, oh, layers, a.seed)
    anim = os.path.join(a.out, "anim-200" if not a.small else "anim-200-small")
    print(f"Animation {aw}x{ah}, {frames} frames -> {anim}")
    make_animation(anim, aw, ah, frames, a.seed + 1)

    with open(os.path.join(a.out, "bench-manifest.txt"), "w") as m:
        m.write(f"seed={a.seed} small={a.small}\n")
        files = [ora] + sorted(os.path.join(anim, f) for f in os.listdir(anim))
        for p in files:
            m.write(f"{sha256(p)}  {os.path.getsize(p):>12}  {os.path.relpath(p, a.out)}\n")
    print("Done. Copy the out folder to the tablet (e.g. Documents/Krita Bench/).")


if __name__ == "__main__":
    main()
