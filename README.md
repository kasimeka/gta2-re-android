# GTA2 RE Android

A native ARM64 Android port of [CriminalRETeam/gta2_re](https://github.com/CriminalRETeam/gta2_re), following Chromium fork conventions: upstream `gta2_re` is not vendored here. A script fetches it into `build/src` at the commit pinned in `upstream/pin.json`, and the patches in `patches/series` are applied on top. `upstream/sources.txt` lists the upstream files the game is built from.

## Patchsets

1. `patches/port/x64/`: 64-bit, ARM64, and Clang portability fixes.
2. `patches/port/opengl/`: OpenGL ES renderer hooks, widescreen HUD anchoring, frame interpolation, camera smoothing, and view bounds and map drawing that cover a tall portrait viewport.
3. `patches/port/android/`: Android run loop, manager UI hook, `PlyDat` fix in the frontend, and input.
4. `patches/mods/lighting.patch`: Dynamic lighting (headlights, brake lights, gunfire, fires, explosions). It applies in game.
5. `patches/mods/day-night.patch`: How the map is lit each frame, as the lighting mods ask it (`src/mods/day-night`, shared by the time of day setting, always dusk, always noon or a day/night cycle, and dynamic lighting).
6. `patches/features/dual-screen/`: Portrait dual-screen layout, with the 3D world on top and the HUD below, plus HUD reflow for subtitles, the wanted level, power-ups, the zone name (kept under the status bar and camera cutout) and the empty weapon slot.
7. `patches/mods/spawn-distance.patch`: A setting for where cars and pedestrians spawn and despawn, from on screen to twice the original distance off screen (the original by default).
8. `patches/features/interpolation.patch`: A frame on every display refresh, with sprites, lights and the camera drawn between logic steps.
9. `patches/mods/birds-eye-camera.patch`: A setting (off by default) that keeps the camera zoomed out instead of rising with driving speed.
10. `patches/fixes/performance/`: Faster versions of a few upstream hot spots, with the same results.
11. `patches/fixes/sound/`: Sounds playing when a level loads stop before its sounds are read in, so none plays half-loaded data.
12. `patches/fixes/trailer-kill-frenzy.patch`: A save made after a kill frenzy on a trailer loads. As in vike's 11.44, `GIVE_WEAPON` and `PUT_CAR_ON_TRAILER` do nothing for a char or car that is missing.
13. `patches/fixes/redneck-crusher.patch`: The Rednecks' car crusher in Residential pays out. The original script puts its reward generator and destructor a block off the conveyor; both are moved onto it, as in B-$hep's fixed `ste.scr`.
14. `patches/fixes/flamethrower-car-entry.patch`: Getting into a car while firing the flamethrower is safe. The flamethrower does nothing once its ped has left the street for the car, and a shot that finds no free bullet object is not fired.
15. `patches/mods/church-arrow.patch`: A setting (off by default) for an extra HUD arrow pointing at the district's church, where the game saves.
16. `patches/mods/radar.patch`: A setting (off by default) for a radar: a map of the area around you with the HUD's arrows on it, at the bottom left of the game view in dual-screen and on the left under the kill frenzy timer otherwise, and a map of the level on the pause screen.

## Layout

The port's own code is in `src/`:

- `port/`: what the original game needs to run, with no Android code: `game/`, `rendering/`, `sound/`, `controls/`, `hud/`, `settings/`, `movies/`, `gamedataimport/`, the OpenGL ES renderer in `gl/`, the Win32 and C runtime shim in `win32/`, the network stub in `network/` and the 64-bit layout checks in `x64/`. A slice that stands in for a Windows, DirectX or MSVC API keeps the headers the game includes for it in its `sdk/` folder.
- `common/`: shared plumbing (logging, asserts, ring buffers).
- `features/`: what the port adds around the original game, such as the dual-screen layout, 3D sound and the texture atlas.
- `mods/`: what changes the game itself, each on the Mods tab: dynamic lighting, spawn distance, the bird's-eye camera, the church arrow and the radar.
- `android/`: everything Android: the window, the frame pacing, audio output, and the calls to and from the app, one folder per feature, with the mods' under `android/mods/`.
- `third_party/`: Swappy and unshield, kept only as far as the app uses them.

The patches are grouped the same way: `patches/port/` makes the game run on Android, `patches/features/` hooks the features in, `patches/mods/` the mods, and `patches/fixes/` fixes or speeds up upstream code, or fixes bugs in the original game's data, without changing what it does otherwise. A slice with one patch has a single file named after it (`patches/mods/radar.patch`); one with several has a folder. `patches/series` gives the order they apply in. `src/android/` splits the same way (`port/`, `features/`, `mods/`), and so does the app's Kotlin: its source sets in `app/src/features/` and `app/src/mods/`, its packages `com.gta2.android.port`, `com.gta2.android.features` and `com.gta2.android.mods`.

## Optional features

Dynamic lighting, the time of day, the radar, the church arrow option, the bird's-eye camera option, the spawn distance setting, dual-screen, 3D sound and the texture atlas are compiled in by default and can be compiled out:

```bash
gradle assembleRelease -Pgta2.fancyLighting=false -Pgta2.timeOfDay=false -Pgta2.radar=false -Pgta2.churchArrow=false -Pgta2.birdsEyeCamera=false -Pgta2.spawnDistance=false -Pgta2.dualScreen=false -Pgta2.sound3d=false -Pgta2.textureAtlas=false
```

`-Pgta2.mods=false` leaves out every mod at once: the game builds as the original, with none of the mods' code, not even a stub, and no Mods tab.

`gradle -q optionalSlices` lists them. That list in `app/build.gradle.kts` is the only place a new one is added: it sets the build flags, CMake's `GTA2_ENABLE_*` switches (each slice's `sources.cmake` calls `gta2_optional_slice`) and the Kotlin source sets, and `scripts/check.sh` builds with each one off.

A feature that's compiled out also disappears from the settings screen. The settings for what the port adds to the original game (dynamic lighting, time of day, the radar, the church arrow, the bird's-eye camera and the spawn distance) are on their own Mods tab. Each mod adds its own rows there and keeps its own keys in the settings file (its `ModSlice`); the build generates `com.gta2.android.mods.Mods`, the list of those it has, from the list in `app/build.gradle.kts`.

## Requirements

Use the Nix dev shell. It pins JDK 21, Gradle 9, the Android SDK (platform 37, build-tools 36.0.0, CMake 3.22.1), and NDK 29.0.14206865, plus the linters and formatters listed under "Checks":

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

Before a release, run `scripts/check.sh`. It runs every check and builds each combination of optional features, so it takes a while.

To sign release builds, add `release.storeFile`, `release.keyAlias`, `release.storePassword` and `release.keyPassword` to `local.properties`.

## Profiling

Profile the release build, with battery saver off (otherwise the phone caps the display at 60 Hz). `<hash>` below is
the folder Gradle created under `app/build/intermediates/cxx/RelWithDebInfo/`.

Record 25 seconds of play:

```bash
adb shell simpleperf record --app com.gta2.android -g --duration 25 -o /data/local/tmp/play.data
adb pull /data/local/tmp/play.data
binary_cache_builder.py -i play.data -lib app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a
report_html.py -i play.data -o play.html
```

`play.html` has a flame graph per thread. `GTA2Game` is the game thread, which also renders.

For memory, record a heap profile with Perfetto's heapprofd and open it in [ui.perfetto.dev](https://ui.perfetto.dev).

To find where gameplay and audio allocate memory, build with `-Pgta2.allocCheck=true`. That build stops the game
if the audio callback allocates, or if a frame in play does once the first 240 are over. Each place that allocates is
logged once, with a backtrace, as it does; turn the log into readable stacks with:

```bash
adb logcat -d -s GTA2_ALLOC > alloc.log
python3 scripts/alloc_sites.py app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a/libgta2native.so alloc.log
```

`-Pgta2.debugChecks=true` turns on upstream's own `assert()`s (release builds compile them out, as `NDEBUG` does in the
port's files) and libc++'s debug hardening. Builds for testing on a phone use both:

```bash
gradle assembleRelease -Pgta2.allocCheck=true -Pgta2.debugChecks=true
```

The code under `src/third_party` is kept only as far as the app uses it. After changing what the app calls, cut what
it no longer uses (this builds the app several times):

```bash
python3 -m scripts.strip_dead_code
```

## Checks

The linters and formatters are configured in the repository and come with the dev shell. Format before committing:

```bash
git ls-files -z 'src/*.cpp' 'src/*.h' 'src/*.hpp' ':!src/third_party' | xargs -0 clang-format -i
git ls-files -z '*.kt' '*.kts' | xargs -0 ktfmt --kotlinlang-style --enable-editorconfig
ruff format
shfmt -w scripts
nixfmt flake.nix
```

Lint:

```bash
gradle detekt                       # Kotlin; also part of `gradle check` and `gradle lintRelease`
ruff check && basedpyright          # Python scripts
shellcheck --enable=all scripts/*.sh

# C++, after a build: <hash> is the folder Gradle created under app/.cxx/RelWithDebInfo/
clang-tidy -p app/.cxx/RelWithDebInfo/<hash>/arm64-v8a src/port/sound/audio.cpp
```

`scripts/check.sh` runs all of these over the whole port, plus `cppcheck` and the formatters in check mode.

Formatting-only commits are listed in `.git-blame-ignore-revs`; to have `git blame` skip them, run
`git config blame.ignoreRevsFile .git-blame-ignore-revs` once.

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

## License

[GNU General Public License v3.0](LICENSE).
