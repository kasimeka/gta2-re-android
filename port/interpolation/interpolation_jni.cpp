// Interpolation on or off.
#include "common/jni_registry.h"
#include "interpolation/interpolation.h"
#include <jni.h>

namespace
{
void SetInterpolation(JNIEnv* /*unused*/, jobject /*unused*/, jboolean on)
{
    PortInterp::SetEnabled(on != 0);
}
} // namespace

namespace PortInterp
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const JNINativeMethod kMethods[] = {
        {"setInterpolation", "(Z)V", reinterpret_cast<void*>(SetInterpolation)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/interpolation/InterpolationNative", kMethods);
}
} // namespace PortInterp
