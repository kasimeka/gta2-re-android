# GTA2 RE Android (Chromium-style Patchset Build)

Native ARM64 Android port of [CriminalRETeam/gta2_re](https://github.com/CriminalRETeam/gta2_re) using a Chromium/ungoogled-chromium/Helium-style patchset workflow. Upstream `gta2_re` is **not** vendored in git; it is fetched into `build/src` and patched cleanly via `patches/series`.

## Patchsets

1. `patches/01-x64/`: 64-bit / ARM64 / Clang portability fixes.
2. `patches/02-opengl/`: OpenGL ES renderer hooks, widescreen HUD anchoring, frame interpolation, smooth camera.
3. `patches/03-android/`: Android runloop slice, Manager UI hook, Frontend `PlyDat` fix, input.
4. `patches/04-lighting/`: Fancy dynamic lighting (headlights, brake lights, fires, explosions) and day/night cycle (on by default via CMake option `GTA2_ENABLE_FANCY_LIGHTING=ON`).

## Build

```bash
# 1. Fetch pinned upstream gta2_re into build/src
python3 scripts/fetch_upstream.py

# 2. Apply the patchsets
python3 scripts/patches.py apply build/src patches

# 3. Build release APK
./gradlew lintRelease assembleRelease -Pandroid.builder.sdkDownload=false
```

## Upgrading Upstream

```bash
python3 scripts/fetch_upstream.py --upgrade
python3 scripts/patches.py check build/src patches
```

## Credits & Inspiration

- [CriminalRETeam/gta2_re](https://github.com/CriminalRETeam/gta2_re) — upstream GTA2 decompilation.
- [reG2-project/reG2](https://github.com/reG2-project/reG2) (GTA2 browser / cross-platform port) — inspiration and reference for dynamic lighting, day/night cycle, and OpenGL port design.
- [gebdag/gta2-rtx-remix](https://github.com/gebdag/gta2-rtx-remix) — inspiration and reference for day/night cycle and synthetic lighting.
