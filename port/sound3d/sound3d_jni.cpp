// Whether to mix 3D sound in 5.1 for the system to spatialize (set by com.gta2.android.sound3d).
#include "common/jni_registry.h"

#include <array>
#include "sound/sound.h"
#include "sound3d/sound3d.h"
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
    return Jni::RegisterNatives(env, "com/gta2/android/sound3d/Sound3dNative", kMethods);
}
} // namespace PortSound3d
