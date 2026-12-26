# Self test

A plugin that drives the real application with synthetic pen events and
checks the paper, QuickShape and ColorDrop features. It is only for desktop
builds and is not in `studio-src/`, so it never gets into the APK.

    cp -r tests/selftest <krita>/plugins/extensions/studioselftest
    echo 'add_subdirectory(studioselftest)' >> <krita>/plugins/extensions/CMakeLists.txt
    # build and install, then
    KRITA_STUDIO_SELFTEST=/tmp/out xvfb-run -s "-screen 0 1600x1000x24" krita --nosplash

Pictures and `result.txt` end up in the folder; Krita exits with 0 when every
check passed.

The test `touch` presses the paper and QuickShape panels of the touch
interface. It only runs when asked for, needs `studiotouch` (on `integration`)
in the same build, and a screen as large as the tablet's:

    STUDIO_TOUCH=1 QT_SCALE_FACTOR=2 KRITA_STUDIO_SELFTEST=/tmp/out \
      KRITA_STUDIO_SELFTEST_ONLY=touch KRITA_STUDIO_SELFTEST_BRUSHES=<folder of make_brushes.py> \
      xvfb-run -s "-screen 0 2960x1848x24" krita --nosplash

The test `editor` (brush panel and its test pad) runs the same way. `exchange`
runs with the others and makes its own assignments; with `STUDIO_TOUCH=1` it
also saves a picture of the panel.

With `STUDIO_TOUCH=1` too: `panels` (symmetry, guides, references, filters,
palettes, several layers at once, the animation strip) and `folders` (export
into `Krita Studio/exports`, adding what lies in `resources`). Both use the
folder named in `KRITA_STUDIO_FOLDER` in place of the visible `Krita Studio`
folder; always set it, they leave files behind.

The test `tools` checks the drawing tools made by `drawing-tools/make_tools.py`:
every group is there, every tool paints, paint markers cover, alcohol markers
build up only where strokes cross, and pencils follow the paper and the tilt.

`styles` does the same for `drawing-tools/make_styles.py`, and checks the paper
colors and "Color the background like this paper".

`draw` paints pictures from a list of strokes instead of testing. It is how the
thumbnails and sample sheets in `drawing-tools/` are made:

    drawing-tools/make_pictures.py thumbs jobs.json
    KRITA_STUDIO_SELFTEST=/tmp/out KRITA_STUDIO_SELFTEST_ONLY=draw \
      KRITA_STUDIO_SELFTEST_DRAW=$PWD/jobs.json xvfb-run krita --nosplash
    drawing-tools/make_pictures.py adopt /tmp/out
    drawing-tools/make_tools.py

For the art style tools use `style_pictures.py` and `make_styles.py` instead.
`style_scenes.py jobs.json` writes eight small pictures in different styles.
Start with an empty output folder: frames that are already there make Krita ask
before it overwrites them, and the test waits for an answer.
