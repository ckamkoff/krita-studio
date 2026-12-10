# Research notes for M0 (checked 2026-12-08)

## Verified

- **Upstream build sequence.** Krita's own CI (`build-tools/ci-scripts/android.yml`
  on master, read directly) clones `krita-deps-management` + `krita-ci-utilities`,
  generates `.kde-ci.yml`, runs `run-ci-build.py --platform Android/<abi>/Qt5/Shared
  --only-build --skip-publishing`, then `build-android-package.py`. KDE's
  dependencies (Qt 5 and the rest) are prebuilt and downloaded, not compiled.
  Our `scripts/build-apk.sh` is that sequence with the release-job variables.
- **Upstream CI image:** `krita-android-sdk36-2204` (Ubuntu 22.04, SDK 36), so
  our runner and container use 22.04 too.
- **Toolchain (master, Aug 2026 bump to Android 16):** targetSdk 36,
  build-tools 36.0.0, NDK 27.3.13750724, minSdk 24, AGP 8.12.0, JDK 17.
  `prepare-tree.sh` re-checks NDK and build-tools against the pinned 5.3.5 tree.
- **Package name.** Upstream's `nightly` (org.krita.next) and `debug`
  (org.krita.debug) builds change only the Gradle application id; namespace
  and Java packages stay `org.krita`. The manifest declares no content
  providers, so nothing else clashes between side-by-side installs. We set a
  full id through `studio.gradle`, the same mechanism.
- **Packaging output.** `build-android-package.py` does not sign anything; with
  package type `release` it runs `assembleRelease` and leaves an unsigned APK
  in `_packaging/`. Signing is ours (`apksigner`).
- **Nanquim's workflow** (`.github/workflows/android.yml`): ubuntu-22.04 runner,
  355-minute job limit, free-disk-space step, `/mnt` work dirs, Temurin 17,
  sdkmanager for platform 36 / build-tools 36.0.0 / NDK 27.3.13750724,
  libstdc++ from the ubuntu-toolchain-r PPA, ccache restored and saved even on
  failure, `apksigner` with secrets, `softprops/action-gh-release` prerelease
  tagged `build-<n>`. Its pin `KRITA_REF` = `1706bc8e0469b330017001fe9ddf89ddbfe15950`.
- **GitHub Actions cost:** standard runners are free for public repos; private
  repos draw on the plan's included usage ($12/month Free, $18/month Pro at
  $0.006/min for Linux 2-core).
- **Action versions** pinned by commit: checkout v7.0.1, setup-java v6.3.0,
  cache v6.1.0, upload-artifact v7.0.2, action-gh-release v3.0.5 (Node 24).

## Where we deliberately differ from Nanquim

- **No auto-generated signing key.** Nanquim creates a key and keeps it in the
  Actions cache when secrets are missing; caches are evicted after 7 days
  unused, which would silently change the key and break updates. We build
  unsigned and publish nothing instead.
- **The pin is checked.** `KRITA_REF` holds the tag *and* commit; the build
  stops if they disagree.
- **Dependency branch from the pinned tree.** Read from the pinned
  `.gitlab-ci.yml` (`DEPS_BRANCH_NAME_ANDROID`) instead of hard-coding master.
- **Full releases, not prereleases**, so Obtainium needs no extra option, and
  versionName = tag, so its version detection works.
- **Release-type build** (`assembleRelease`) under our own id, not `nightly`.

## Not yet verified (will be by the first CI run or on the tablet)

1. Settled by the first CI runs (2026-12-10): there is no `v5.3.5` tag.
   Krita 5.3.5 (Qt5) and 6.0.5 (Qt6) ship from one tag, `v6.0.5`, which is
   commit `1706bc8e...` (Nanquim's pin). `KRITA_REF` now pins that tag and
   also checks the source defines version 5.3.5.
2. The 5.3.5 `build.gradle` was not read directly (master was); the hook's
   guard checks and the toolchain check cover the differences that matter.
3. First cold build time on a 4-core runner. Nanquim's 355-minute limit
   suggests it is long. If run 1 times out, ccache is saved and run 2 resumes.
4. `docker/Dockerfile` is written but has not been built here (Google's SDK
   host is not reachable from this environment). CI is the primary path.
5. Whether stock Krita's `qDebug` output reaches logcat without
   `ANDROID_ENABLE_STDIO_FORWARDING` (the workflow's "Measurement build" option
   turns it on).
6. Whether `adb shell input stylus swipe` reaches Krita as pen input.

## Sources

- docs.krita.org/en/untranslatable_pages/building/build_krita_for_android.html
- github.com/KDE/krita (mirror of invent.kde.org/graphics/krita): android.yml, build-android-package.py, packaging/android/apk/
- mail.kde.org/pipermail/kimageshop/2026-August/017443.html (SDK 36 bump)
- github.com/isaiasdaniel290308-bot/Nanquim (README, KRITA_REF, .github/workflows/android.yml)
- docs.github.com/en/billing/concepts/product-billing/github-actions
- Obtainium wiki: app tracking and version detection
