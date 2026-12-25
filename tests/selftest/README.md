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
