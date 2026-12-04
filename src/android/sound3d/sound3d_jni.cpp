// Whether to mix 3D sound in 5.1 for the system to spatialize (set by com.gta2.android.features.sound3d).
#include "android/common/jni_registry.h"
#include "android/natives.h"

#include <array>
#include "sound/sound.h"
#include <jni.h>

namespace
{
void SetSpatialized(JNIEnv* /*unused*/, jobject /*unused*/, jboolean enabled)
{
    PortAudio::SetOutputLayout((enabled != 0U) ? PortAudio::OutputLayout::Surround51 : PortAudio::OutputLayout::Stereo);
}
} // namespace

namespace PortSound3d
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setSpatialized", "(Z)V", SetSpatialized),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/features/sound3d/Sound3dNative", kMethods);
}
} // namespace PortSound3d
