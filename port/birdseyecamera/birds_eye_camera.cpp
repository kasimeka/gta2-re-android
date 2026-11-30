// The camera height Kotlin selects (com.gta2.android.birdseyecamera), read by the 08-birds-eye-camera patch.
#include "birdseyecamera/birds_eye_camera.h"

#include <jni.h>
#include <optional>

#include "common/jni_registry.h"

using PortBirdsEyeCamera::CameraHeight;

namespace
{
CameraHeight gHeight = CameraHeight::Rising;

constexpr auto HeightOf(jint id) -> std::optional<CameraHeight>
{
    switch (id)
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

void SetCameraHeight(JNIEnv* /*unused*/, jobject /*unused*/, jint id)
{
    const std::optional<CameraHeight> height = HeightOf(id);
    GTA2_ASSERT(height.has_value(), "unknown camera height id %d", id);
    gHeight = *height;
}
} // namespace

auto PortBirdsEyeCamera::Height() -> CameraHeight
{
    return gHeight;
}

auto PortBirdsEyeCamera::RegisterNatives(JNIEnv* env) -> bool
{
    static const JNINativeMethod kMethods[] = {
        {"setCameraHeight", "(I)V", reinterpret_cast<void*>(SetCameraHeight)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/birdseyecamera/BirdsEyeCameraNative", kMethods);
}
