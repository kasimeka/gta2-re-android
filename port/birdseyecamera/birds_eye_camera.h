// The bird's-eye camera slice's facade: an option to keep the camera zoomed out instead of rising with driving speed
// (08-birds-eye-camera patch). Compiled out with GTA2_ENABLE_BIRDS_EYE_CAMERA=OFF (GTA2_BIRDS_EYE_CAMERA=0): the patch
// then leaves its hooks out and birds_eye_camera_off.cpp binds nothing. The game's sources are gnu++17 and see only the
// first part.
#pragma once
#include <stdint.h>

namespace PortBirdsEyeCamera
{
// Kotlin's CameraHeight sends these ids.
enum class CameraHeight : int32_t
{
    Rising = 0,   // the original: the camera rises with driving speed
    BirdsEye = 1, // held at a fast cruise's height and centred on the player
};

// The selected height (Kotlin sets it).
CameraHeight Height();

// Blocks above the usual height the camera stays at: about what a car going 0.25 blocks a tick gets, a fast cruise
// for most cars (nyc.gci max_speed: median 0.30), as ApplyCarVelocityCameraOffset raises it (16 * speed).
constexpr int32_t LiftBlocks(CameraHeight height)
{
    switch (height)
    {
    case CameraHeight::Rising:
        return 0;
    case CameraHeight::BirdsEye:
        return 4;
    }
    __builtin_unreachable();
}
static_assert(LiftBlocks(CameraHeight::Rising) == 0);
} // namespace PortBirdsEyeCamera

#if __cplusplus > 201703L
#include <jni.h>

namespace PortBirdsEyeCamera
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortBirdsEyeCamera
#endif
