// The bird's-eye camera slice's facade: an option to keep the camera zoomed out instead of rising with driving speed
// (birds-eye-camera patch). Compiled out with GTA2_ENABLE_BIRDS_EYE_CAMERA=OFF (GTA2_BIRDS_EYE_CAMERA undefined): the
// patch then leaves its hooks out and src/android/mods/birds-eye-camera binds nothing.
#pragma once
#include <stdint.h>
#include <utility>

namespace PortBirdsEyeCamera
{
// Kotlin's CameraHeight sends these ids.
enum class CameraHeight : int32_t
{
    Rising = 0,   // the original: the camera rises with driving speed
    BirdsEye = 1, // held at a fast cruise's height and centred on the player
};

// The selected height (Kotlin sets it through src/android/mods/birds-eye-camera).
CameraHeight Height();
void SetHeight(CameraHeight height);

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
    std::unreachable();
}
static_assert(LiftBlocks(CameraHeight::Rising) == 0);
} // namespace PortBirdsEyeCamera
