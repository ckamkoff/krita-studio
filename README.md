# Krita Studio

Krita, built for one device: the Galaxy Tab S11 Ultra. Stock Krita plus our
own refinements, installed beside stock Krita and updated hands-free from
GitHub Releases through Obtainium.

Licence: GPLv3, like Krita. The source for every published APK is this repo
plus the Krita commit pinned in `KRITA_REF`.

## How the build works (pin and overlay)

```
KRITA_REF        Krita tag, the commit it must resolve to, and the Qt5 version it must define
studio.env       our package name, ABI, build-number offset
patches/         hook patches, applied with git am (none yet)
hooks/           tiny scripted edits (M0: one line that loads studio.gradle)
studio-src/      all our own files, copied over the Krita tree
scripts/         prepare-tree, build-apk, sign-apk, setup-toolchain, local-build
docker/          the same toolchain as a container, for local Linux builds
bench/           benchmark assets generator and adb measurement tool
docs/            signing, Obtainium, baseline protocol, research notes
```

1. `scripts/prepare-tree.sh` fetches Krita at `KRITA_TAG`, checks it is
   `KRITA_COMMIT`, applies `patches/`, copies `studio-src/`, runs `hooks/`,
   and commits the result as one "Krita Studio overlay" commit.
2. `scripts/build-apk.sh <n>` runs Krita's own CI tooling (KDE's prebuilt
   Android dependencies, `run-ci-build.py`, `build-android-package.py`) and
   checks the APK's package name and version with `aapt2`.
3. `scripts/sign-apk.sh` signs with the Krita Studio key (v2/v3 schemes) and,
   if `STUDIO_CERT_SHA256` is set, refuses any other key.
4. `.github/workflows/android.yml` does all of that on GitHub Actions and
   publishes `KritaStudio-<version>-arm64-v8a.apk` as a Release.

## Identity

| | |
|---|---|
| Package | `krita.studio` (never change it) |
| App name | Krita Studio |
| Version | `5.3.5.<build>` = Krita version + build number; Git tag `v5.3.5.<build>` |
| versionCode | `MMmmpp` + 4-digit build, e.g. 5.3.5 build 12 = 503050012 |

Stock Krita is `org.krita`, Krita's nightlies and Nanquim are `org.krita.next`,
so all three install side by side.

## Docs

- [docs/signing.md](docs/signing.md): create and store the signing key (once, for life)
- [docs/obtainium.md](docs/obtainium.md): install and auto-update on the tablet
- [docs/baseline.md](docs/baseline.md): M0 benchmark set and latency baseline
- [docs/research-notes.md](docs/research-notes.md): what was verified, and what is still open

## Updating Krita

Change both lines in `KRITA_REF`, push, and read the build log: the pin
check, the toolchain-version check and each hook fail loudly if upstream moved
something they depend on.
