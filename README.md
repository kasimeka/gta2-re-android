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

## Optional features

Dynamic lighting, dual-screen, the wider spawn distance, the bird's-eye camera option and 3D sound are compiled in by default and can be compiled out:

```bash
gradle assembleRelease -Pgta2.fancyLighting=false -Pgta2.dualScreen=false -Pgta2.wideSpawn=false -Pgta2.birdsEyeCamera=false -Pgta2.sound3d=false
```

Each property sets the CMake option (`GTA2_ENABLE_FANCY_LIGHTING`, `GTA2_ENABLE_DUAL_SCREEN`, `GTA2_ENABLE_WIDE_SPAWN`, `GTA2_ENABLE_BIRDS_EYE_CAMERA`, `GTA2_ENABLE_SOUND_3D`). All but the spawn distance also swap their Kotlin code for a stub that does nothing and hide their settings; the spawn distance has no setting.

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

`scripts/check.sh` runs every check (patch series, dead code, dependency audit, and a release build with lint for the default, all-off and each-feature-off configurations) and stops at the first failure.

To sign release builds, add `release.storeFile`, `release.keyAlias`, `release.storePassword` and `release.keyPassword` to `local.properties`.

## Profiling

Profile the release build. It's optimised and profileable, and the unstripped library with symbols stays in
`app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a/`. The dev shell has `simpleperf` and its scripts on
`PATH`. Turn battery saver off first, or the phone caps the display at 60 Hz.

Record 25 seconds of play:

```bash
adb shell simpleperf record --app com.gta2.android -g --duration 25 -o /data/local/tmp/play.data
adb pull /data/local/tmp/play.data
binary_cache_builder.py -i play.data -lib app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a
report_html.py -i play.data -o play.html
```

`play.html` has a flame graph per thread. `GTA2Game` is the game thread, which also renders.

For memory, record a heap profile with Perfetto's heapprofd and open it in [ui.perfetto.dev](https://ui.perfetto.dev).

To catch allocations on the hot paths, build with `-Pgta2.allocCheck=true`. That build aborts if the game thread
allocates during play or the audio callback allocates, and logs why under the `GTA2_ASSERT` tag.

## Dead-code checks

```bash
# Kotlin: unused imports, private members and parameters
detekt --input app/src --excludes "**/*_off/**" --build-upon-default-config

# C++: functions nothing calls, across the port and the patched game
mkdir -p build/cppcheck && cppcheck --enable=unusedFunction --cppcheck-build-dir=build/cppcheck -j 8 --std=c++17 --language=c++ \
  -DGTA2_FANCY_LIGHTING=1 -DGTA2_DUAL_SCREEN=1 -DGTA2_WIDE_SPAWN=1 -DGTA2_BIRDS_EYE_CAMERA=1 -DGTA2_ALLOC_CHECK=0 \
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
