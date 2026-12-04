// Interpolation on or off.
#include "android/common/jni_registry.h"
#include "android/natives.h"

#include <array>
#include "interpolation/interpolation.h"
#include <jni.h>

namespace
{
void SetInterpolation(JNIEnv* /*unused*/, jobject /*unused*/, jboolean enabled)
{
    PortInterp::SetEnabled(enabled != 0);
}
} // namespace

namespace PortInterp
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setInterpolation", "(Z)V", SetInterpolation),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/features/interpolation/InterpolationNative", kMethods);
}
} // namespace PortInterp
