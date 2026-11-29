// Whether to mix 3D sound in 5.1 for the system to spatialize (set by com.gta2.android.sound3d).
#include "common/jni_registry.h"
#include "sound/audio.h"

namespace
{
void SetSpatialized(JNIEnv*, jobject, jboolean on)
{
    gta2_audio_set_output_channels(on ? 6 : 2);
}
} // namespace

namespace PortSound3d
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setSpatialized", "(Z)V", reinterpret_cast<void*>(SetSpatialized)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/sound3d/Sound3dNative", kMethods);
}
} // namespace PortSound3d
