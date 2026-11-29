# GTA2 RE Android

A native ARM64 Android port of [CriminalRETeam/gta2_re](https://github.com/CriminalRETeam/gta2_re), following Chromium fork conventions: upstream `gta2_re` is not vendored here. A script fetches it into `build/src` at a pinned commit, and the patches in `patches/series` are applied on top.

## Patchsets

1. `patches/01-x64/`: 64-bit, ARM64, and Clang portability fixes.
2. `patches/02-opengl/`: OpenGL ES renderer hooks, widescreen HUD anchoring, frame interpolation, camera smoothing, and view bounds and map drawing that cover a tall portrait viewport.
3. `patches/03-android/`: Android run loop, manager UI hook, `PlyDat` fix in the frontend, and input.
4. `patches/04-lighting/`: Dynamic lighting (headlights, brake lights, fires, explosions) and a day/night cycle. Lighting options apply in game.
5. `patches/05-dual-screen/`: Portrait dual-screen layout, with the 3D world on top and the HUD below, plus HUD reflow for subtitles, the wanted level, power-ups, the zone name (kept under the status bar and camera cutout) and the empty weapon slot.
6. `patches/06-spawn-distance/`: Cars and pedestrians spawn and despawn well off screen.
7. `patches/07-interpolation/`: A frame on every display refresh, with sprites, lights and the camera drawn between logic steps.
8. `patches/08-birds-eye-camera/`: A setting (off by default) that keeps the camera zoomed out instead of rising with driving speed.

## Layout

Port code is organised as vertical slices: each feature owns its code end to end. The C++ slices are in `port/`, and the Kotlin slices mirror their names under `app/src/main/java/com/gta2/android/`.

| Slice | What it does |
|---|---|
| `game` | Engine lifecycle: start, GL surface, one engine slice per frame, pause |
| `rendering` | GLES3 renderer, the game's GBH and DMA video driver interfaces, camera |
| `hud` | In-game HUD scale and edge anchoring |
| `dualscreen` | Portrait dual-screen panels and the viewport HUD pass |
| `lighting` | Dynamic lights and the day/night cycle |
| `sound` | AAudio mixer behind the game's Miles Sound System calls |
| `sound3d` | The game's 3D sound mode: sounds placed around the listener, in 5.1 for Android's Spatializer on headphones that support it, otherwise in stereo |
| `movies` | Bink stand-in (C++ only) |
| `controls` | Touch overlay, gamepad and keyboard, DirectInput |
| `gamedataimport` | First-run download, installer unpacking, folder import |
| `settings` | Settings screen and storage, game options |

Shared plumbing lives in `port/common/` (Win32 and C-runtime shims, JNI registration) and `port/compat/` (Windows headers). Each slice binds its own natives in `JNI_OnLoad` with `RegisterNatives`, so the library exports no `Java_*` symbols.

### Optional features

Dynamic lighting, dual-screen, the wider spawn distance, the bird's-eye camera option and 3D sound are compiled in by default and can be compiled out:

```bash
gradle assembleRelease -Pgta2.fancyLighting=false -Pgta2.dualScreen=false -Pgta2.wideSpawn=false -Pgta2.birdsEyeCamera=false -Pgta2.sound3d=false
```

Each property sets the CMake option (`GTA2_ENABLE_FANCY_LIGHTING`, `GTA2_ENABLE_DUAL_SCREEN`, `GTA2_ENABLE_WIDE_SPAWN`, `GTA2_ENABLE_BIRDS_EYE_CAMERA`, `GTA2_ENABLE_SOUND_3D`). All but the spawn distance also set a `BuildConfig` flag that hides their settings; the spawn distance has no setting.

## Requirements

Use the Nix dev shell. It pins JDK 21, Gradle 9, the Android SDK (platform 37, build-tools 36.0.0, CMake 3.22.1), and NDK 29.0.14206865, plus `cppcheck` and `detekt` for dead-code checks:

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
gradle lintRelease assembleRelease
```

To sign release builds, add `release.storeFile`, `release.keyAlias`, `release.storePassword` and `release.keyPassword` to `local.properties`.

## Dead-code checks

```bash
# Kotlin: unused imports, private members and parameters
detekt --input app/src/main/java --build-upon-default-config

# C++: functions nothing calls, across the port and the patched game
mkdir -p build/cppcheck && cppcheck --enable=unusedFunction --cppcheck-build-dir=build/cppcheck -j 8 --std=c++17 --language=c++ \
  -DGTA2_PORT=1 -DGTA2_PORT_64BIT=1 -DGTA2_PORT_ANDROID=1 -DGTA2_FANCY_LIGHTING=1 -DGTA2_WIDE_SPAWN=1 -DGTA2_BIRDS_EYE_CAMERA=1 \
  -Iport -Iport/compat -Iport/lighting -Ibuild/src/Source -Ibuild/src -Ibuild/case-aliases \
  port build/src/Source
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
