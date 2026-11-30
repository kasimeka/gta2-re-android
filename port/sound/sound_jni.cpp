// Master volume for the AAudio mixer.
#include "common/jni_registry.h"
#include "sound/audio.h"

namespace
{
void SetMasterVolume(JNIEnv*, jobject, jint volume)
{
    PortAudio::SetMasterVolume(PortAudio::Volume::Of(volume));
}
} // namespace

namespace PortSound
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setMasterVolume", "(I)V", reinterpret_cast<void*>(SetMasterVolume)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/sound/SoundNative", kMethods);
}
} // namespace PortSound
