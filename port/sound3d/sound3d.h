// 3D sound: the game's own 3D mode (sound_obj, cSampleManager) hands each sound's place to a DirectSound3D-style
// provider. This slice is that provider's placement: where a sound is around the listener becomes a gain for each
// output speaker, stereo or 5.1. The output is 5.1 when the system can spatialize it (Android's Spatializer, for
// headphones); the Kotlin side finds that out (com.gta2.android.sound3d). The slice defines the sound slice's
// PortAudio::Placement3d; sound3d_off.cpp does when it is compiled out.
#pragma once
#include <jni.h>

#include "sound/sound.h"

namespace PortSound3d
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSound3d
