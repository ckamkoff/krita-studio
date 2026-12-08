#!/usr/bin/env python3
"""Krita Studio baseline measurements over adb (Windows, macOS or Linux).

Needs: Python 3.9+, Android platform-tools (adb) on PATH, the tablet with
USB or Wireless debugging on and this computer authorised.

Every command appends rows to bench/out/results.csv
(time, label, package, metric, value, unit, note) so runs can be compared.

Usage: python3 bench/baseline.py [--pkg P] [--label L] <command> [options]
  --pkg defaults to Krita Studio; --label tags the rows (e.g. "M0 studio 5.3.5.1")

Commands
  info                    device, Android build, display modes, installed Krita builds
  startup [--runs 5]      cold start time (am start -W), app killed between runs
  mem [--note TEXT]       memory (dumpsys meminfo TOTAL PSS) of the running app
  thermal                 thermal status and temperatures
  strokes [--count 20 --ms 400 --source stylus]
                          draw a fixed zigzag of injected pen strokes on the canvas
  trace [same options, --no-strokes]
                          20 s Perfetto trace while the strokes run;
                          open the .pftrace at https://ui.perfetto.dev
  logcat [--seconds 30]   save logcat (Krita FPS / brush-speed debug lines)

Packages
  stock Krita:   org.krita
  Krita Studio:  krita.studio
"""
import argparse
import csv
import datetime as dt
import os
import re
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
RESULTS = os.path.join(OUT, "results.csv")
ACTIVITY = "org.krita.android.MainActivity"


def adb(*args, check=True, capture=True, stdin=None):
    r = subprocess.run(["adb", *args], input=stdin, capture_output=capture, text=True)
    if check and r.returncode != 0:
        sys.exit(f"adb {' '.join(args)} failed:\n{r.stderr or r.stdout}")
    return r.stdout if capture else ""


def sh(cmd, **kw):
    return adb("shell", cmd, **kw)


def record(label, pkg, metric, value, unit="", note=""):
    os.makedirs(OUT, exist_ok=True)
    new = not os.path.exists(RESULTS)
    with open(RESULTS, "a", newline="") as fh:
        w = csv.writer(fh)
        if new:
            w.writerow(["time", "label", "package", "metric", "value", "unit", "note"])
        w.writerow([dt.datetime.now().isoformat(timespec="seconds"), label, pkg, metric, value, unit, note])
    print(f"  {metric}: {value} {unit} {note}".rstrip())


def cmd_info(a):
    props = {k: sh(f"getprop {k}").strip() for k in (
        "ro.product.model", "ro.build.version.release", "ro.build.version.sdk",
        "ro.build.fingerprint", "ro.soc.model")}
    for k, v in props.items():
        record(a.label, "-", k, v)
    modes = sh("dumpsys display | grep -iE 'refreshRate|mActiveMode|renderFrameRate' | head -8", check=False)
    print(modes)
    for pkg in ("org.krita", "krita.studio", "org.krita.next"):
        d = sh(f"dumpsys package {pkg} | grep -E 'versionName|versionCode' | head -2", check=False).split()
        if d:
            record(a.label, pkg, "installed", " ".join(d))
    record(a.label, "-", "wm size", sh("wm size").strip())


def cmd_startup(a):
    print(f"Cold start of {a.pkg}, {a.runs} runs. Do not touch the tablet.")
    for i in range(a.runs):
        sh(f"am force-stop {a.pkg}")
        time.sleep(a.rest)
        out = sh(f"am start -W -n {a.pkg}/{ACTIVITY}")
        total = re.search(r"TotalTime:\s*(\d+)", out)
        wait = re.search(r"WaitTime:\s*(\d+)", out)
        record(a.label, a.pkg, "startup_total", total.group(1) if total else "?", "ms",
               f"run {i + 1}; WaitTime {wait.group(1) if wait else '?'} ms")
        time.sleep(a.settle)
    print("Note: am start -W stops at Android's first frame (splash). Also time 'tap icon -> canvas usable' with a stopwatch.")


def cmd_mem(a):
    out = sh(f"dumpsys meminfo {a.pkg}")
    m = re.search(r"TOTAL PSS:\s*(\d+)", out) or re.search(r"^\s*TOTAL\s+(\d+)", out, re.M)
    record(a.label, a.pkg, "total_pss", int(m.group(1)) // 1024 if m else "?", "MB", a.note)
    g = re.search(r"Graphics:\s*(\d+)", out)
    if g:
        record(a.label, a.pkg, "graphics", int(g.group(1)) // 1024, "MB", a.note)


def cmd_thermal(a):
    out = sh("dumpsys thermalservice")
    status = re.search(r"Thermal Status:\s*(\d+)", out)
    record(a.label, "-", "thermal_status", status.group(1) if status else "?", "", "0=none .. 6=shutdown")
    temps = re.findall(r"Temperature\{mValue=([\d.]+), mType=(\d+), mName=(\w+)", out)
    for val, _typ, name in temps[:12]:
        record(a.label, "-", f"temp_{name}", val, "C")


def screen_size():
    m = re.search(r"(\d+)x(\d+)", sh("wm size").splitlines()[-1])
    w, h = int(m.group(1)), int(m.group(2))
    return (max(w, h), min(w, h))  # landscape


def run_strokes(a):
    w, h = screen_size()
    x0, x1 = int(w * 0.30), int(w * 0.70)
    ys = [int(h * (0.30 + 0.40 * i / max(1, a.count - 1))) for i in range(a.count)]
    t0 = time.time()
    for i, y in enumerate(ys):
        xa, xb = (x0, x1) if i % 2 == 0 else (x1, x0)
        sh(f"input {a.source} swipe {xa} {y} {xb} {y + int(h * 0.02)} {a.ms}")
    return time.time() - t0


def cmd_strokes(a):
    print(f"Drawing {a.count} strokes of {a.ms} ms with source '{a.source}'.")
    took = run_strokes(a)
    record(a.label, a.pkg, "stroke_script_wall", f"{took:.1f}", "s", f"{a.count}x{a.ms}ms {a.source}")


def cmd_trace(a):
    cfg_path = os.path.join(HERE, "perfetto-krita.pbtx")
    with open(cfg_path) as fh:
        cfg = fh.read()
    stamp = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    remote = f"/data/misc/perfetto-traces/krita-{stamp}.pftrace"
    local = os.path.join(OUT, f"trace-{a.label}-{stamp}.pftrace")
    os.makedirs(OUT, exist_ok=True)
    print("Starting a 20 s Perfetto trace; strokes start in 2 s.")
    tracer = threading.Thread(target=lambda: adb("shell", f"perfetto --txt -c - -o {remote}", stdin=cfg))
    tracer.start()
    time.sleep(2)
    if not a.no_strokes:
        run_strokes(a)
    tracer.join()
    adb("pull", remote, local)
    sh(f"rm -f {remote}", check=False)
    record(a.label, a.pkg, "trace", os.path.basename(local), "", "open at ui.perfetto.dev")


def cmd_logcat(a):
    adb("logcat", "-c")
    print(f"Capturing logcat for {a.seconds} s. Paint now.")
    time.sleep(a.seconds)
    out = adb("logcat", "-d", "-v", "time")
    path = os.path.join(OUT, f"logcat-{a.label}-{dt.datetime.now():%Y%m%d-%H%M%S}.txt")
    os.makedirs(OUT, exist_ok=True)
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(out)
    fps = re.findall(r"Requested FPS:\s*([\d.]+)", out)
    if fps:
        vals = sorted(float(v) for v in fps)
        record(a.label, a.pkg, "krita_requested_fps_median", f"{vals[len(vals) // 2]:.1f}", "fps", f"{len(vals)} samples")
    else:
        print("  No 'Requested FPS' lines: enable the framerate debug option in Krita, or use a logcat build.")
    record(a.label, a.pkg, "logcat", os.path.basename(path))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--label", default="baseline", help="free text, e.g. 'M0 studio 5.3.5.1'")
    ap.add_argument("--pkg", default="krita.studio")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("info")
    p = sub.add_parser("startup"); p.add_argument("--runs", type=int, default=5)
    p.add_argument("--rest", type=float, default=10, help="seconds idle before each launch")
    p.add_argument("--settle", type=float, default=20, help="seconds to let Krita finish loading")
    p = sub.add_parser("mem"); p.add_argument("--note", default="")
    sub.add_parser("thermal")
    for name in ("strokes", "trace"):
        p = sub.add_parser(name)
        p.add_argument("--count", type=int, default=20)
        p.add_argument("--ms", type=int, default=400)
        p.add_argument("--source", default="stylus", help="stylus or touchscreen")
        if name == "trace":
            p.add_argument("--no-strokes", action="store_true", help="trace only; you paint by hand")
    p = sub.add_parser("logcat"); p.add_argument("--seconds", type=int, default=30)
    a = ap.parse_args()
    adb("get-state")
    {"info": cmd_info, "startup": cmd_startup, "mem": cmd_mem, "thermal": cmd_thermal,
     "strokes": cmd_strokes, "trace": cmd_trace, "logcat": cmd_logcat}[a.cmd](a)


if __name__ == "__main__":
    main()
