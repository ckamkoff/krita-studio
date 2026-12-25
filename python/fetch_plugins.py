#!/usr/bin/env python3
"""Fetch the plugin pack (python/plugins.json) into a Krita source tree.

Usage: fetch_plugins.py <krita-source-dir>
Result: <krita>/plugins/python/studio/{pykrita,actions,licenses}
"""
import fnmatch
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
dest = Path(sys.argv[1]) / "plugins/python/studio"
pack = json.loads((here / "plugins.json").read_text())["plugins"]
LICENCE_TEXT = {"GPL-3.0-or-later": "GNU GENERAL PUBLIC LICENSE",
                "MPL-2.0": "Mozilla Public License"}


def git(*args, cwd):
    subprocess.run(["git", "-c", "advice.detachedHead=false", *args], cwd=cwd, check=True)


shutil.rmtree(dest, ignore_errors=True)
for d in ("pykrita", "actions", "licenses"):
    (dest / d).mkdir(parents=True)

for p in pack:
    module = p["module"]
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / module
        src.mkdir()
        git("init", "-q", cwd=src)
        git("fetch", "-q", "--depth=1", p["repo"], p["commit"], cwd=src)
        git("checkout", "-q", "FETCH_HEAD", cwd=src)
        licence = (src / "LICENSE").read_text(errors="replace")
        if LICENCE_TEXT[p["license"]].lower() not in licence[:400].lower():
            sys.exit(f"{module}: LICENSE is no longer {p['license']}; check before bundling")
        for patch in sorted((here / "plugin-patches").glob(f"{module}-*.patch")):
            print(f"   {patch.name}")
            git("apply", "--whitespace=nowarn", str(patch), cwd=src)

        def skip(folder, names, root=src / module, rules=p.get("exclude", [])):
            rel = Path(folder).relative_to(root)
            drop = {n for n in names if n == "__pycache__"}
            for n in names:
                if any(fnmatch.fnmatch(str(rel / n), r) for r in rules):
                    drop.add(n)
            return drop

        shutil.copytree(src / module, dest / "pykrita" / module, ignore=skip)
        shutil.copy(src / p["desktop"], dest / "pykrita" / f"{module}.desktop")
        for a in p["actions"]:
            shutil.copy(src / a, dest / "actions" / f"{module}.action")
        (dest / "licenses" / f"{module}.txt").write_text(
            f"{p['name']}\n{p['repo']} at {p['commit']}\nLicence: {p['license']}\n\n{licence}")
        print(f"== plugin {p['name']} @ {p['commit'][:7]} ({p['license']})")
