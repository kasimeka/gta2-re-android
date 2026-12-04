// Master volume for the AAudio mixer.
#include "android/common/jni_registry.h"
#include "android/natives.h"

#include <array>
#include <jni.h>
#include "sound/sound.h"

namespace
{
void SetMasterVolume(JNIEnv* /*unused*/, jobject /*unused*/, jint volume)
{
    PortAudio::SetMasterVolume(PortAudio::Volume::Of(volume));
}
} // namespace

namespace PortSound
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setMasterVolume", "(I)V", SetMasterVolume),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/port/sound/SoundNative", kMethods);
}
} // namespace PortSound
