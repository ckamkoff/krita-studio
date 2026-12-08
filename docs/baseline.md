# M0 baseline: benchmark set and measurement protocol

Goal: record how stock Krita 5.3.5 behaves on the Galaxy Tab S11 Ultra, so
every later change (M1 compile flags, ADPF hints, GPU path; M3 latency work)
is judged against real numbers. Rule from the design: measure first, change
one thing at a time, keep only measured wins.

Measure **two apps** with the same protocol:
- **Stock Krita 5.3.5** (`org.krita`, from Play or download.kde.org)
- **Krita Studio M0** (`krita.studio`, our build of the same
  code). It should match stock within noise; if it doesn't, our build setup
  differs from KDE's and we find out why before M1.

## What you need

- The tablet, charged above 80 %.
- A computer with Python 3.9+ and Android platform-tools (`adb`).
- On the tablet: Settings > About tablet > Software information > tap
  "Build number" 7 times; then Developer options > USB debugging (or Wireless
  debugging) on. Connect and accept the "Allow USB debugging" prompt.
- A phone that films slow motion (240 fps or more) and a phone stand.
- Benchmark files: on the computer run
  `python3 bench/make_bench_assets.py` (needs `pip install pillow numpy`;
  takes a few minutes, makes ~300 MB), then copy `bench/out/` to the tablet,
  e.g. `adb push bench/out "/sdcard/Documents/Krita Bench"`.

## Fixed conditions (write them down once, keep them for every run)

- [ ] One UI: Display > Motion smoothness = Adaptive (120 Hz).
- [ ] Battery > Performance profile = Standard (record which one you use).
- [ ] Power saving off, "Adaptive battery" as it is, airplane mode on.
- [ ] Brightness fixed (auto off) at the level you paint at.
- [ ] Not charging during runs (charging heats the tablet).
- [ ] 10 minutes idle between test blocks; run `thermal` before each block and
      wait if status isn't 0.
- [ ] Each app freshly launched once after install before measuring (the first
      launch copies resources and is slower; measure it separately in B1).
- [ ] In Krita: Settings > Configure Krita > record the **Performance** page
      (memory limit, swap, threads, frame-rate limit) and the **Display** page
      (renderer, texture/scaling options) with screenshots. Don't change them
      for the baseline.
- [ ] Canvas view: same for every test: "Canvas only" mode (View menu), zoom
      "Fit page", same rotation.

Repeat every numeric test **3 times** and keep the median.

## The benchmark set

| ID | Test | Material | How it's measured |
|---|---|---|---|
| B0 | Device info | - | `baseline.py info` |
| B1 | Cold start | empty | `baseline.py startup` (5 runs) + stopwatch "tap icon to canvas ready"; first launch after install timed separately |
| B2 | Open large file | `bench-8k-50layers.ora` (7680×4320, 51 layers) | stopwatch from tapping the file to layers docker populated; then `baseline.py mem --note "8k open"` |
| B3 | Big soft brush | B2 document, new layer on top, preset **b) Airbrush Soft**, size 1000 px | `baseline.py trace` (injected zigzag) and 10 s of hand painting under `trace --no-strokes` |
| B4 | Textured dry brush | same, preset **h) Chalk Grainy**, size 300 px | as B3 |
| B5 | Smudge | same, preset **k) Blender Smear**, size 300 px, on a painted layer | as B3 |
| B6 | Fine ink (latency reference) | new 4000×4000 document, preset **d) Ink-2 Fineliner**, size 8 px | B8 slow-motion method |
| B7 | Liquify | B2 document, a painted layer, Transform tool > Liquify > Move, size 500 | `trace --no-strokes` while dragging for 10 s; note any visible lag |
| B8 | Pen-to-pixel latency | B6 setup | slow-motion video, below |
| B9 | Animation | File > Import Animation Frames: `anim-200/` (200 frames, 1920×1080) at 24 fps | time the import; play with looping: note the real fps Krita shows and whether it drops after the cache fills; `mem --note "anim"`; time File > Render Animation to MP4 |
| B10 | Memory after a session | after B3 to B7 | `baseline.py mem --note "after strokes"` |

Preset names are Krita's defaults; if one is missing on Android, pick the
nearest and write its name in the notes.

## Commands (run from the repo folder)

For stock Krita add `--pkg org.krita`; for Krita Studio leave it out. Always
give a label, e.g. `--label "M0 stock"` or `--label "M0 studio 5.3.5.1"`.

```
python3 bench/baseline.py --label "M0 studio" info
python3 bench/baseline.py --label "M0 studio" thermal
python3 bench/baseline.py --label "M0 studio" startup --runs 5
python3 bench/baseline.py --label "M0 studio B3" trace          # strokes injected while tracing
python3 bench/baseline.py --label "M0 studio B3 hand" trace --no-strokes
python3 bench/baseline.py --label "M0 studio" mem --note "after B3"
python3 bench/baseline.py --label "M0 studio" logcat --seconds 30
```

Check once at the start: run `baseline.py strokes --count 3` with a brush
selected. If the strokes pan or zoom the canvas instead of painting, add
`--source touchscreen` (then enable finger painting in Krita for the test).
Injected strokes have fixed pressure and skip the digitizer, so they measure
the engine and rendering, not the pen.

Results land in `bench/out/results.csv`, traces in `bench/out/*.pftrace`.

### Reading a trace

Open the `.pftrace` at https://ui.perfetto.dev. Find the Krita process and
expand it: the **Actual Timeline** track shows each frame, coloured by whether
it was on time (green) or janky (red/yellow). Note for the stroke window:
how many frames, how many janky, and the longest frame. The CPU frequency
tracks show how quickly the cores ramp when a stroke starts (this is what ADPF
hints in M1 should improve).

### Krita's own counters

Settings > Configure Krita > Performance > Advanced: turn on "Debug logging
of OpenGL framerate" and "Debug logging for brush rendering speed" for the
`logcat` run only, then turn them off again. If nothing appears in logcat,
those messages need a "logcat" build: Actions > Android arm64 > Run workflow
with "Measurement build" ticked; it is uploaded as a run artifact, never
released.

Krita's hidden stylus queue-latency tracker (`trackTabletEventLatency`) has
no switch in the app and Android keeps Krita's settings file private, so it
can't be turned on in a stock build. A small measurement hook for it is the
first M1 item; B8 covers end-to-end latency for M0.

## B8: pen-to-pixel latency with slow motion

1. Phone on a stand, filming the tablet screen square-on, close enough that a
   10 cm line fills most of the frame. Slow motion at 240 fps or higher.
2. In Krita (B6 setup), draw quick straight lines with the S Pen, about 10 cm
   long, steady speed, 10 lines.
3. Do the same in **Samsung Notes** with its pen tool: that is the native
   low-latency reference on this hardware.
4. On the computer, step frame by frame. For each line pick a moment in the
   middle of the stroke and count frames until the ink reaches the point where
   the pen tip was. Latency = frames ÷ fps (e.g. 9 frames at 240 fps = 37.5 ms).
   Also note the gap distance between the tip and the line end.
5. Record the median of the 10 lines per app in `results.csv` by hand
   (metric `pen_to_pixel`, unit `ms`).

## Results sheet

Fill in once both apps are measured (medians):

| Test | Stock Krita | Krita Studio M0 | Notes |
|---|---|---|---|
| B1 cold start (am start -W) | | | |
| B1 tap to canvas ready | | | |
| B1 first launch after install | | | |
| B2 open 8K/51 layers | | | |
| B2 memory after open | | | |
| B3 soft brush: janky frames / longest frame | | | |
| B4 chalk: janky frames / longest frame | | | |
| B5 smudge: janky frames / longest frame | | | |
| B7 liquify: janky frames / longest frame | | | |
| B8 pen-to-pixel (Samsung Notes = ...) | | | |
| B9 import / playback fps / MP4 render time | | | |
| B10 memory after session | | | |
| Thermal status at end | | | |

M0 is complete when this table is filled and Krita Studio sits beside stock
Krita on the tablet.
