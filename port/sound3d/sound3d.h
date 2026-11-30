// 3D sound: the game's own 3D mode (sound_obj, cSampleManager) hands each sound's place to a DirectSound3D-style
// provider. This slice is that provider's placement: where a sound is around the listener becomes a gain for each
// output speaker, stereo or 5.1. The output is 5.1 when the system can spatialize it (Android's Spatializer, for
// headphones); the Kotlin side finds that out (com.gta2.android.sound3d).
#pragma once

#include "sound/audio.h"

namespace PortSound3d
{
// A sound at (right, ahead) of the listener, in blocks, as the game passes it (x, -y): full volume within minDist,
// quieter as minDist / distance out to maxDist.
struct Source
{
    float right = 0.0f;
    float ahead = 0.0f;
    float minDist = 1.0f;
    float maxDist = 16.0f;
};

// Whether the game is offered a 3D provider (compiled in: sound3d.cpp; out: sound3d_off.cpp).
bool Available();

PortAudio::SpeakerGains Place(const Source& source, PortAudio::Volume volume, PortAudio::OutputLayout layout);
} // namespace PortSound3d
