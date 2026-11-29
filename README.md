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

## Asserts and the allocation check

The port's asserts stay on in every build, release included: `GTA2_ASSERT(condition, "printf-style message", ...)` from `port/common/gta2_assert.h`, which `port/compat/port_prefix.h` makes available to port code and patches alike, and `assert()` in port sources (they undo CMake's `-DNDEBUG`). Upstream sources keep `NDEBUG`, so upstream's own `assert()` calls stay off. A failed one aborts with file:line, the condition and the message in logcat under the tag `GTA2_ASSERT`.

The allocation check is a developer variant, off by default. It counts each thread's heap allocations and frees (every `malloc`-family call in the library, wrapped by the linker, and every replaceable `operator new`/`delete`, which allocate through them) and checks the hot paths:

- the game thread, once a level is in play: the first `kAllocWarmupRefreshes` refreshes (`port/game/game_thread.cpp`) may allocate and each one that does is logged; after that a refresh that allocates fails an assert;
- the audio callback: every callback, from the first.

```bash
gradle assembleRelease -Pgta2.allocCheck=true
adb install -r app/build/outputs/apk/release/app-release.apk
adb logcat -s GTA2_GAME:I GTA2_ASSERT:*
```

`GTA2_ALLOC warm-up refresh N: allocations=A frees=F` lines show what loading costs; `GTA2_ALLOC warm-up over` marks the start of the check, and a `GTA2_ALLOC ... refreshes in play, none allocated` line follows every 600 refreshes. A failure aborts with `GTA2_ALLOC refresh N in play: ...` or `GTA2_ALLOC audio callback: ...`; to find the caller, record a heap profile of the same build (see "Profiling"). To check other code, wrap it with `AllocCheck::ThisThread()` and `AllocCheck::AssertNoneSince(before, "what")` from `port/common/alloc_check.h`; both compile to nothing in the default build. The C++ runtime and Swappy are linked into the library, so their allocations are counted; allocations libc makes for itself (`strdup`, `fopen`) and the GL driver's are not.

## Profiling

Profile the release build: it is optimised, `profileable` from the shell, and built with debug info. The APK carries the stripped `libgta2native.so`, which exports only `JNI_OnLoad`; the unstripped one used for symbols is `app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a/libgta2native.so` (the most recently modified one is the build you installed). The dev shell puts `simpleperf`, its Python scripts, `llvm-symbolizer` and `llvm-readelf` from the NDK on `PATH`.

```bash
gradle assembleRelease
adb install -r app/build/outputs/apk/release/app-release.apk
```

Turn battery saver off first: with it on, HyperOS and others cap the display at 60 Hz. The game's logs tell you the rate: `GTA2_PACE` (tag `GTA2_GAME`, every 600 refreshes) shows `interval=8.33ms` at 120 Hz, `GTA2_PERF` reports the frame's own work every 120 frames, and `GTA2_HITCH` each late refresh in play.

### CPU time with simpleperf

Record 25 s while playing actively (walk, drive, press buttons), or while sitting idle in the menus, with the logs alongside:

```bash
mkdir -p prof && cd prof
adb logcat -c
adb logcat -v time -s GTA2_GAME GTA2_PERF GTA2_HITCH > play.log &
adb shell simpleperf record --app com.gta2.android -g --duration 25 -o /data/local/tmp/play.data
kill %1
adb pull /data/local/tmp/play.data
binary_cache_builder.py -i play.data -lib ../app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a
```

`binary_cache_builder.py` copies the unstripped library (matched by build id) and the device's system libraries into `binary_cache/`, which the reports read for symbols:

```bash
simpleperf report -i play.data --symfs binary_cache --sort comm -n                    # per thread
simpleperf report -i play.data --symfs binary_cache --comms GTA2Game --sort dso -n    # GPU driver / our library / kernel
simpleperf report -i play.data --symfs binary_cache --comms GTA2Game --sort dso,symbol -n | grep libgta2native   # our functions
report_html.py -i play.data -o play.html                                              # flame graphs, per thread
```

`GTA2Game` is the game thread (it renders too); the UI thread is `com.gta2.android`, the mixer runs in `AudioTrack`'s thread and Swappy's in `Thread-N`. Without `binary_cache`, `llvm-symbolizer --obj=<unstripped libgta2native.so> --functions=short --inlines 0x<offset>` turns a raw offset into a function.

Cycles per frame: a thread's cycles are its share of the report's `Event count` (`--sort comm`). The frame rate is 600 refreshes ÷ the seconds between consecutive `GTA2_PACE` lines in `play.log` (in the menus, 30 fps: one `GTA2_PERF` line every 4.0 s). Then cycles per frame = thread cycles ÷ (25 s × fps). A play run is valid only if the event count is in the order of 10 G cycles (a fraction of that means the game was not running the whole window) and `GTA2_PACE` shows the expected interval. Totals swing about 10% with the scene, so compare per-frame figures and each function's share within a thread, over several runs.

### Heap allocations with Perfetto's heapprofd

heapprofd (Android 10 and later) records every `malloc` and `free` with its call stack. Record the allocations made while playing, using the device's own `perfetto`:

```bash
cat > heap.cfg <<'EOF'
duration_ms: 25000
buffers { size_kb: 131072 }
data_sources {
  config {
    name: "android.heapprofd"
    heapprofd_config {
      process_cmdline: "com.gta2.android"
      sampling_interval_bytes: 1
      shmem_size_bytes: 8388608
      block_client: true
    }
  }
}
EOF
adb shell perfetto --txt -c - -o /data/misc/perfetto-traces/heap.pftrace < heap.cfg
adb pull /data/misc/perfetto-traces/heap.pftrace
```

`sampling_interval_bytes: 1` records every allocation rather than a sample, which is what finding a steady-state allocation needs. To name the library's frames, symbolise the trace with Perfetto's `traceconv` (`curl -LO https://get.perfetto.dev/traceconv && chmod +x traceconv`):

```bash
PERFETTO_BINARY_PATH=../app/build/intermediates/cxx/RelWithDebInfo/<hash>/obj/arm64-v8a ./traceconv symbolize heap.pftrace > heap.symbols
cat heap.pftrace heap.symbols > heap-symbolized.pftrace
```

Open `heap-symbolized.pftrace` in [ui.perfetto.dev](https://ui.perfetto.dev): the heap profile track on the app's process shows a flame graph of allocations by call stack ("Total malloc count" shows how often, not just how much).

## Dead-code checks

```bash
# Kotlin: unused imports, private members and parameters
detekt --input app/src/main/java --build-upon-default-config

# C++: functions nothing calls, across the port and the patched game
mkdir -p build/cppcheck && cppcheck --enable=unusedFunction --cppcheck-build-dir=build/cppcheck -j 8 --std=c++17 --language=c++ \
  -DGTA2_PORT=1 -DGTA2_PORT_64BIT=1 -DGTA2_PORT_ANDROID=1 -DGTA2_FANCY_LIGHTING=1 -DGTA2_WIDE_SPAWN=1 -DGTA2_BIRDS_EYE_CAMERA=1 -DGTA2_ALLOC_CHECK=0 \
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
