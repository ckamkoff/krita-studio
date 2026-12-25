#!/usr/bin/env python3
"""Small pictures in different art styles, as strokes for the self test's
`draw` mode (see tests/selftest/README.md). They show what the papers and the
tools of make_styles.py do together.

    style_scenes.py <jobs.json> [part of a name ...]
"""
import json
import math
import random
import sys

S = 640


def path(points, pressure=0.7, step=6, start=None, end=None):
    """Smooth curve through points; pressure may be a number or a function of 0..1"""
    p = [points[0]] + list(points) + [points[-1]]
    dense = []
    for a, b, c, d in zip(p, p[1:], p[2:], p[3:]):
        n = max(2, int(math.dist(b, c) / step))
        for i in range(n):
            t = i / n
            dense.append(tuple(0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t
                                      + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t ** 3) for k in (0, 1)))
    dense.append(tuple(points[-1]))
    f = pressure if callable(pressure) else lambda t: pressure
    return [[round(x, 2), round(y, 2), round(max(0.02, min(1, f(i / (len(dense) - 1)))), 3), 0, 0, 0.3] for i, (x, y) in enumerate(dense)]


def swell(top, low=0.05):
    return lambda t: low + (top - low) * math.sin(math.pi * t) ** 0.8


def taper(top, low=0.05):
    return lambda t: low + (top - low) * (1 - t) ** 0.8


class Scene:
    def __init__(self, name, paper, ground, seed=1, **more):
        self.job = {"out": name + ".png", "w": S, "h": S, "bg": ground, "paper": paper, "shadow": 0.45, "highlight": 0.3, "strokes": [], **more}
        self.r = random.Random(seed)

    def draw(self, tool, color, size, points, pressure=0.7, step=6):
        self.job["strokes"].append({"tool": tool, "color": color, "size": size, "points": path(points, pressure, step)})

    def fill(self, tool, color, size, x1, y1, x2, y2, gap, pressure=0.8, wobble=0):
        """Back and forth in one stroke, like filling an area by hand"""
        points, y, right = [], y1, True
        while y <= y2:
            row = [(x1, y), ((x1 + x2) / 2, y + self.r.uniform(-wobble, wobble)), (x2, y)]
            points += row if right else row[::-1]
            y, right = y + gap, not right
        self.draw(tool, color, size, points, pressure, 9)

    def ridge(self, y, height, seed, detail=5):
        r = random.Random(seed)
        waves = [(r.uniform(0.6, 1.4) * (k + 1), r.uniform(0, 6.3), 1 / (k + 1)) for k in range(detail)]
        return lambda x: y - height * sum(w * math.sin(f * x / S * 4 + p) for f, p, w in waves) / 1.7


def linocut():
    s = Scene("linocut", "cartridge", "#f3ead6")
    s.fill("t1) Block ink", "#1d2b46", 190, 40, 120, 600, 560, 88)
    cut = "t2) Lino cutter"
    for k in range(34):                     # sun with rays
        a = math.pi * (1 + k / 33)
        r1, r2 = 96 + 8 * (k % 2), s.r.uniform(170, 330)
        s.draw(cut, "#ffffff", 13, [(320 + r1 * math.cos(a), 330 + r1 * math.sin(a)), (320 + r2 * math.cos(a), 330 + r2 * math.sin(a))], taper(1))
    for k in range(9):
        s.draw(cut, "#ffffff", 20, [(320 - math.sqrt(max(0, 78 ** 2 - (k * 9) ** 2)), 326 - k * 9), (320 + math.sqrt(max(0, 78 ** 2 - (k * 9) ** 2)), 326 - k * 9)], 1)
    for layer, (y, h) in enumerate(((350, 26), (430, 34), (510, 30))):   # hills with cut furrows
        top = s.ridge(y, h, 5 + layer)
        s.draw(cut, "#ffffff", 11, [(x, top(x)) for x in range(44, 600, 40)], swell(1, 0.4))
        for x in range(56, 596, 17):
            lean = (18 if layer % 2 else -22) + s.r.uniform(-5, 5)
            s.draw(cut, "#ffffff", 9, [(x, top(x) + 16), (x + lean * 0.4, top(x) + 38), (x + lean, top(x) + s.r.uniform(48, 70))], taper(0.9))
    s.fill("t4) Riso ink", "#ff6a4d", 62, 262, 262, 378, 330, 24, 0.9)
    return s.job


def sumi():
    s = Scene("ink-wash", "washi", "#f2ebda", 3, shadow=0.35)
    for y, h, c in ((250, 60, "#8b9096"), (330, 45, "#5d6268")):
        top = s.ridge(y, h, int(y))
        s.draw("v3) Half-loaded", c, 150, [(x, top(x) + 40) for x in range(-40, 700, 60)], 0.8)
    s.fill("v4) Pale wash", "#40464e", 170, 0, 380, 640, 470, 60, 0.7)
    for x, lean, w in ((150, 24, 34), (215, -12, 26), (520, -30, 30)):   # bamboo
        y = 660
        while y > -40:
            up = s.r.uniform(105, 140)
            a, b = x + lean * (660 - y) / 700, x + lean * (660 - y + up) / 700
            s.draw("v1) Sumi brush", "#1b1d22", w, [(a, y), ((a + b) / 2, y - up / 2), (b, y - up + 9)], lambda t: 0.72 + 0.28 * abs(2 * t - 1) ** 3)
            y -= up
    for x, y, a in ((190, 120, 0.5), (205, 135, 1.1), (170, 125, 2.2), (185, 140, 2.8), (235, 300, 0.3), (225, 310, 0.9), (215, 300, 2.5),
                    (480, 170, 2.3), (490, 180, 2.8), (505, 175, 0.6), (500, 190, 1.4), (470, 330, 2.6), (480, 340, 2.0)):
        n = s.r.uniform(85, 130)
        s.draw("v1) Sumi brush", "#22252b", 30, [(x, y), (x + 0.5 * n * math.cos(a), y + 0.5 * n * math.sin(a) - 6), (x + n * math.cos(a), y + n * math.sin(a))], lambda t: 0.9 * math.sin(math.pi * min(1, t * 1.02 + 0.06)) ** 0.9)
    s.draw("v2) Dry sumi", "#2a2c31", 90, [(300, 590), (420, 560), (620, 585)], taper(0.9, 0.2))
    s.fill("t1) Block ink", "#b3261e", 40, 566, 60, 594, 92, 14, 1)
    s.draw("t2) Lino cutter", "#ffffff", 7, [(568, 66), (592, 66)], 0.9)
    s.draw("t2) Lino cutter", "#ffffff", 7, [(580, 60), (580, 92)], 0.9)
    s.draw("t2) Lino cutter", "#ffffff", 7, [(566, 82), (594, 82)], 0.9)
    return s.job


def watercolor():
    s = Scene("watercolor", "cold-press", "#fbf8f0", 4, shadow=0.35)
    s.fill("w2) Flat wash", "#6fa8d6", 170, 60, 100, 580, 230, 95, 0.9, 10)
    s.fill("w4) Wet-in-wet", "#e8a07a", 170, 90, 260, 560, 290, 40, 0.7)
    for y, h, c, tool in ((330, 40, "#6d7fb0", "w3) Granulating"), (420, 34, "#4f8076", "w3) Granulating"), (510, 24, "#7d9440", "w1) Round water brush")):
        top = s.ridge(y, h, int(y) + 1)
        s.draw(tool, c, 125, [(x, top(x) + 40) for x in range(50, 600, 50)], 0.95)
    for x, y, h in ((140, 520, 120), (182, 535, 90), (470, 530, 140), (520, 540, 100)):
        s.draw("w1) Round water brush", "#2f5d46", h * 0.62, [(x, y - h), (x + 4, y - h * 0.5), (x, y)], lambda t: 0.12 + 0.88 * t)
    s.draw("w5) Dry watercolor", "#a8763e", 70, [(70, 590), (300, 575), (580, 592)], 0.45)
    for x, y in ((90, 80), (545, 330), (400, 590)):
        s.draw("w6) Water drops", "#c0527c", 120, [(x, y), (x + 60, y + 20)], 0.7)
    for x, y, w in ((300, 150, 26), (352, 176, 20), (396, 140, 16)):
        s.draw("p6) Dip pen", "#39424e", 9, [(x - w, y - 6), (x - w * 0.5, y - 12), (x, y), (x + w * 0.5, y - 13), (x + w, y - 8)], swell(0.8, 0.2))
    return s.job


def comic():
    s = Scene("print", "newsprint", "#ece3cf", 5)
    s.fill("t5) Grain shader", "#0078bf", 150, 30, 60, 610, 260, 60, lambda t: 0.85 - 0.75 * t)
    ring = lambda r, n=40, x=320, y=250: [(x + r * math.cos(6.3 * k / n), y + r * math.sin(6.3 * k / n)) for k in range(n + 1)]
    s.draw("t4) Riso ink", "#ffcf33", 130, ring(65), 1)
    s.draw("t6) Dot screen", "#f0443a", 100, ring(82), lambda t: 0.5 + 0.45 * math.sin(6.3 * t - 0.4))
    for k, (y, c) in enumerate(((400, "#ff5c7a"), (470, "#00838a"), (560, "#2b3a78"))):
        top = s.ridge(y, 34, 31 + k)
        s.draw("t4) Riso ink", c, 110, [(x, top(x) + 45) for x in range(10, 660, 40)], 1)
        s.draw("t7) Line screen", "#1d2440", 80, [(x, top(x) + 62) for x in range(10, 660, 40)], lambda t: 0.1 + 0.7 * t)
        s.draw("p7) Brush pen", "#15182a", 13, [(x, top(x) - 8) for x in range(0, 670, 40)], swell(0.95, 0.35))
    s.draw("p7) Brush pen", "#15182a", 14, ring(130), lambda t: 0.55 + 0.4 * math.sin(6.3 * t))
    for x, y, w in ((110, 150, 60), (520, 110, 74), (560, 230, 44)):
        s.draw("p7) Brush pen", "#15182a", 12, [(x - w, y), (x - w * .5, y - 24), (x, y - 12), (x + w * .5, y - 30), (x + w, y)], swell(0.9))
    return s.job


def scratchboard():
    s = Scene("scratchboard", "black-cotton", "#191a1e", 6, shadow=0.3, highlight=0.2)
    knife, white = "u3) Scratch knife", "#f4f1e8"
    ring = lambda r: [(440 + r * math.cos(6.3 * k / 30), 150 + r * math.sin(6.3 * k / 30)) for k in range(31)]
    for r in range(6, 66, 6):
        s.draw(knife, white, 7, ring(r), 0.8 - 0.004 * r)
    for r in range(84, 250, 15):
        for k in range(int(r / 9)):
            a = 6.28 * k / int(r / 9) + r
            s.draw(knife, white, 5, [(440 + r * math.cos(a), 150 + r * math.sin(a)), (440 + r * math.cos(a + 0.18), 150 + r * math.sin(a + 0.18))], swell(max(0.1, 0.8 - r / 300)))
    left = [(300, 640), (290, 520), (330, 400), (300, 280), (330, 190)]             # feather
    spine = path(left, 1, 5)
    s.draw(knife, white, 9, left, taper(1, 0.2))
    for i in range(12, len(spine) - 2, 2):
        x, y = spine[i][:2]
        t = i / len(spine)
        n = 120 * math.sin(math.pi * min(1, t * 1.02)) ** 0.6 * s.r.uniform(0.82, 1.05)
        for side in (-1, 1):
            s.draw(knife, white, 6, [(x, y), (x + side * n * 0.5, y - n * 0.34), (x + side * n * 0.86, y - n * 0.82)], taper(0.9))
    for k in range(5):
        s.draw("u4) Multi-needle", white, 56, [(20, 610 - 26 * k), (120, 590 - 26 * k), (230, 612 - 26 * k)], swell(0.9))
        s.draw("u4) Multi-needle", white, 56, [(390, 610 - 22 * k), (500, 588 - 22 * k), (630, 606 - 22 * k)], swell(0.9))
    return s.job


def oil():
    s = Scene("oil", "cotton-canvas", "#c98f5e", 7, shadow=0.5)
    brush = "x1) Heavy oil"
    for y, c in ((40, "#3f5c96"), (100, "#6b7fb4"), (160, "#c98aa0"), (215, "#eda566"), (262, "#f8cf7a")):
        for part in range(3):
            x = part * 220 - 30
            s.draw(brush, c, 96, [(x, y + s.r.uniform(-12, 12)), (x + 130, y + s.r.uniform(-16, 16)), (x + 270, y + s.r.uniform(-12, 12))], 0.9)
    s.draw("x2) Palette knife", "#fff0c0", 74, [(400, 236), (446, 232)], 1)
    for y, c in ((320, "#27506e"), (370, "#2c6480"), (425, "#22485f"), (490, "#1c3b52"), (560, "#16304a"), (620, "#122a42")):
        for part in range(3):
            x = part * 220 - 30
            s.draw(brush, c, 92, [(x, y + s.r.uniform(-8, 8)), (x + 140, y + s.r.uniform(-14, 14)), (x + 280, y + s.r.uniform(-8, 8))], 0.9)
    for k in range(20):
        y = 318 + 15 * k
        w = 16 + 2.6 * k
        x = 422 + s.r.uniform(-24, 24)
        s.draw("x2) Palette knife", s.r.choice(["#ffd98a", "#f5a964", "#fff1cc"]), 17, [(x - w, y), (x + w, y + s.r.uniform(-3, 3))], 0.95)
    s.draw("x2) Palette knife", "#2a1d22", 44, [(120, 405), (190, 418), (262, 402)], 1)
    s.draw("x2) Palette knife", "#f3e6d2", 84, [(186, 268), (190, 330), (188, 384)], 1)
    s.draw("x2) Palette knife", "#d9564a", 56, [(226, 304), (230, 345), (228, 382)], 1)
    return s.job


def engraving():
    s = Scene("engraving", "parchment", "#e9dbb8", 8, shadow=0.3)
    ink = "#2b1f18"
    s.fill("u1) Engraver", ink, 120, 30, 60, 610, 560, 60, lambda t: 0.18 + 0.32 * t)
    s.fill("u1) Engraver", ink, 90, 30, 470, 610, 600, 45, 0.8)
    for r in (95, 40):
        s.draw("x3) Flat gouache", "#efe3c4", 150, [(320 + r * math.cos(6.4 * k / 20), 290 + r * math.sin(6.4 * k / 20)) for k in range(21)], 1)
    for r in range(4, 22):                 # a globe out of dots: dark away from the light
        rad = r * 7.2
        s.draw("u2) Stippler", ink, 34, [(320 + rad * math.cos(6.3 * k / 40), 290 + rad * math.sin(6.3 * k / 40)) for k in range(41)],
               lambda t, rad=rad: 0.02 + 0.95 * max(0, (rad / 160) ** 1.4 * (0.45 + 0.6 * math.cos(6.3 * t - 0.8))))
    s.draw("p6) Dip pen", ink, 13, [(320 + 163 * math.cos(6.35 * k / 40), 290 + 163 * math.sin(6.35 * k / 40)) for k in range(41)], lambda t: 0.6 + 0.35 * math.cos(6.3 * t - 0.8))
    s.draw("t9) Drypoint", ink, 30, [(120, 520), (300, 500), (540, 528)], swell(1))
    return s.job


def night():
    s = Scene("effects", "blueprint", "#1b2b4a", 9, shadow=0.35)
    for k in range(3):
        r = 18 + 26 * k
        s.draw("y1) Metal leaf", "#d9a636", 58, [(200 + r * math.cos(6.4 * i / 16), 190 + r * math.sin(6.4 * i / 16)) for i in range(17)], 0.8)
    for x1, y1, x2, y2 in ((330, 60, 600, 130), (60, 330, 260, 400)):
        s.draw("y2) Glitter", "#c9d6ff", 90, [(x1, y1), ((x1 + x2) / 2, (y1 + y2) / 2 + 20), (x2, y2)], 0.5)
    s.draw("y3) Neon tube", "#ff2f9e", 120, [(340, 330), (380, 240), (440, 215), (480, 270), (440, 340), (500, 400), (580, 330)], 0.8)
    s.draw("y3) Neon tube", "#28d7ff", 90, [(330, 420), (420, 450), (520, 440), (600, 470)], 0.8)
    s.draw("y6) Mosaic", "#2f97a5", 38, [(28, 612), (612, 612)], 0.9)
    s.draw("y6) Mosaic", "#c8553d", 38, [(28, 572), (612, 572)], 0.9)
    s.draw("y4) Embroidery", "#f2d7a0", 30, [(40, 530), (180, 500), (320, 532), (460, 502), (610, 530)], 0.8)
    s.draw("y5) Leaves", "#6fa04b", 54, [(40, 470), (110, 430), (200, 470), (290, 480)], 0.8)
    s.draw("y7) Spray can", "#ff8a3c", 160, [(560, 210), (590, 190)], 0.7)
    return s.job


SCENES = [linocut, sumi, watercolor, comic, scratchboard, oil, engraving, night]


def main():
    jobs = [make() for make in SCENES]
    only = sys.argv[2:]
    with open(sys.argv[1], "w") as f:
        json.dump([j for j in jobs if not only or any(o in j["out"] for o in only)], f)


if __name__ == "__main__":
    main()
