// Natives of com.gta2.android.mods.birdseyecamera: the camera height Kotlin selects.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "birds-eye-camera/birds_eye_camera.h"

#include <jni.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"

using PortBirdsEyeCamera::CameraHeight;

namespace
{
constexpr auto HeightOf(jint heightId) -> std::optional<CameraHeight>
{
    switch (heightId)
    {
    case static_cast<jint>(CameraHeight::Rising):
        return CameraHeight::Rising;
    case static_cast<jint>(CameraHeight::BirdsEye):
        return CameraHeight::BirdsEye;
    default:
        return std::nullopt;
    }
}
static_assert(HeightOf(1) == CameraHeight::BirdsEye && !HeightOf(2));

void SetCameraHeight(JNIEnv* /*unused*/, jobject /*unused*/, jint heightId)
{
    const std::optional<CameraHeight> height = HeightOf(heightId);
    GTA2_ASSERT(height.has_value(), "unknown camera height id %d", heightId);
    PortBirdsEyeCamera::SetHeight(*height);
}
} // namespace

auto PortBirdsEyeCamera::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setCameraHeight", "(I)V", SetCameraHeight),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/mods/birdseyecamera/BirdsEyeCameraNative", kMethods);
}
