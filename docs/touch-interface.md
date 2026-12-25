# Touch interface

Plugin `studio-src/plugins/extensions/studiotouch`, added to the build by `hooks/40-touch-plugin.sh`.

- It never replaces Krita's desktop interface. It switches on Krita's canvas-only mode, which hides everything, and floats its own QML panels over the canvas.
- Touch layout with nothing attached; desktop layout with a keyboard, mouse, DeX or external display. The user can override this for the hardware that is connected.
- Default buttons: `layout.json`. A long press on a button assigns another command; that is stored in `kritarc` under `[StudioTouch]`.
- Other plugins add controls to the "Studio" panel by setting properties on an action, without linking to this one: see `StudioFeatureModel` in `StudioModels.h`.
- `patches/0040` fixes undo of animation length changes, which the animation strip depends on.
- `patches/0041` keeps canvas-only mode when Krita hides and shows its window, which it does on Android after opening a document.
- Java that only C++ calls belongs in package `org.krita.android`; ProGuard strips others from the release APK.

## Trying it without a tablet

Build Krita's pinned commit for Linux with Qt 5, with `studio-src/`, `patches/` and hook 40 applied, then run
`STUDIO_TOUCH=1 QT_SCALE_FACTOR=2 krita` in a 2960x1848 window. The right mouse button stands in for the S Pen button.
