// Interpolation on or off. Kotlin's binding still lives on RenderingNative.
#include "common/jni_registry.h"
#include "interpolation/interpolation.h"

namespace
{
void SetInterpolation(JNIEnv*, jobject, jboolean on)
{
    PortInterp::SetEnabled(on != 0);
}
} // namespace

namespace PortInterp
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setInterpolation", "(Z)V", reinterpret_cast<void*>(SetInterpolation)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/rendering/RenderingNative", kMethods);
}
} // namespace PortInterp
