# GTA2 RE Android (Chromium-Style Patchset Build)

A native ARM64 Android port of [CriminalRETeam/gta2_re](https://github.com/CriminalRETeam/gta2_re). The project follows the Chromium, ungoogled-chromium, and Helium approach: upstream `gta2_re` is not vendored in this repo. Instead, the script fetches it into `build/src` at a pinned commit, and the patches in `patches/series` are applied on top.

## Patchsets

1. `patches/01-x64/`: 64-bit, ARM64, and Clang portability fixes.
2. `patches/02-opengl/`: OpenGL ES renderer hooks, widescreen HUD anchoring, frame interpolation, and camera smoothing.
3. `patches/03-android/`: Android run loop, manager UI hook, `PlyDat` fix in the frontend, and input.
4. `patches/04-lighting/`: Dynamic lighting (headlights, brake lights, fires, explosions) and a day/night cycle. Both are on by default. The CMake option `GTA2_ENABLE_FANCY_LIGHTING` turns them off.
5. `patches/05-dual-screen/`: Portrait dual-screen layout, with the 3D world on top and the HUD below, plus HUD reflow for subtitles, the wanted level, and power-ups.

Port code that isn't a patch lives under `port/`. Android app code lives under `app/`.

## Requirements

Use the Nix dev shell. It pins JDK 21, the Android SDK (platform 37, build-tools 36.0.0, CMake 3.22.1), and NDK 29.0.14206865:

```bash
nix develop
```

It writes `local.properties` for you if the file doesn't exist.

## Build

```bash
# 1. Fetch the pinned upstream gta2_re into build/src
python3 scripts/fetch_upstream.py

# 2. Apply the patchsets
python3 scripts/patches.py apply build/src patches

# 3. Build the release APK
./gradlew lintRelease assembleRelease -Pandroid.builder.sdkDownload=false
```

## Upgrading Upstream

```bash
python3 scripts/fetch_upstream.py --upgrade
python3 scripts/patches.py check build/src patches
```

If the check fails, update the affected patches before you commit the new upstream pin.

## Credits and Inspiration

- [CriminalRETeam/gta2_re](https://github.com/CriminalRETeam/gta2_re): the upstream GTA2 decompilation this port is built on.
- [reG2-project/reG2](https://github.com/reG2-project/reG2): the GTA2 browser and cross-platform port. Used as a reference for dynamic lighting, the day/night cycle, and the OpenGL port design.
- [gebdag/gta2-rtx-remix](https://github.com/gebdag/gta2-rtx-remix): a reference for the day/night cycle and synthetic lighting.
