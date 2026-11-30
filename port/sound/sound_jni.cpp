// Master volume for the AAudio mixer.
#include "common/jni_registry.h"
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
    static const JNINativeMethod kMethods[] = {
        {"setMasterVolume", "(I)V", reinterpret_cast<void*>(SetMasterVolume)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/sound/SoundNative", kMethods);
}
} // namespace PortSound
