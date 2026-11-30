// 3D sound: the game's own 3D mode (sound_obj, cSampleManager) hands each sound's place to a DirectSound3D-style
// provider. This slice is that provider's placement: where a sound is around the listener becomes a gain for each
// output speaker, stereo or 5.1. The output is 5.1 when the system can spatialize it (Android's Spatializer, for
// headphones); the Kotlin side finds that out (com.gta2.android.sound3d).
#pragma once
#include <jni.h>

#include <optional>

#include "sound/sound.h"

namespace PortSound3d
{
// The placement for the sound slice (PortAudio::SetPlacer); none when the slice is compiled out (sound3d_off.cpp).
std::optional<PortAudio::Placer> Placer();
bool RegisterNatives(JNIEnv* env);
} // namespace PortSound3d
