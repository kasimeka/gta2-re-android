# Third-party code

Each project is kept only as far as the port builds and calls it; everything else was deleted.

- `swappy/`: the Android Frame Pacing library (Swappy), OpenGL half only, from AOSP
  [platform/frameworks/opt/gamesdk](https://android.googlesource.com/platform/frameworks/opt/gamesdk) `main` at
  `044fd03c` (Swappy 2.3.0-alpha01), Apache-2.0 (`swappy/LICENSE`). Changed here: the fence queue and the frame-time
  window are fixed rings (`games-frame-pacing/common/FixedRing.h`), so a frame allocates nothing; the
  choreographer shim no longer redeclares functions NDK 29 already declares; its display listener is the app's Kotlin
  `com.gta2.android.framepacing.SwappyDisplayManager`, loaded through the app's class loader
  (`ANDROIDGAMESDK_NO_BINARY_DEX_LINKAGE`).
- `unshield/`: [twogood/unshield](https://github.com/twogood/unshield) `main` at `3914dffb`, MIT (`unshield/LICENSE`).
  Only the library; `lib/libunshield_export.h` is the header unshield's CMake generates.
