# Installing and updating with Obtainium

The workflow publishes each build as a GitHub Release tagged `v5.3.5.<build>`
with one APK: `KritaStudio-5.3.5.<build>-arm64-v8a.apk`. The APK's
versionName is the same `5.3.5.<build>`, so Obtainium can compare versions.

## Add the app (once)

1. Obtainium > Add App.
2. App source URL: `https://github.com/ckamkoff/krita-studio`
3. Options:
   - Include prereleases: **off** (releases are full releases).
   - Filter APKs by regular expression: `^KritaStudio-.*-arm64-v8a\.apk$`
     (measurement builds are never published, but this keeps it exact).
   - If the repo is private: add a GitHub personal access token (read-only,
     Contents) in Obtainium's settings for GitHub, or it cannot see releases.
4. Add, then Install. Android asks once to allow Obtainium to install apps.

## Check it installed beside stock Krita

Settings > Apps should list both **Krita** and **Krita Studio**. Or over adb:
`adb shell pm list packages | grep -iE "krita"` shows `org.krita` and
`krita.studio`.

## After the second release

Confirm Obtainium offers the update by itself and installs it over the first
one without uninstalling. If it ever shows an update that never goes away,
turn off "Version detection" for this app in Obtainium (it then tracks the
release tag alone) and tell me, so we can adjust the version scheme.
