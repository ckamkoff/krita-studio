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
