// Built instead of the sound3d slice when GTA2_ENABLE_SOUND_3D=OFF: no 3D provider is offered, so the game keeps
// its 2D sound (it pans each sound itself) whatever its 3D setting says.
#include "sound3d/sound3d.h"

bool PortAudio::Placement3d::Available()
{
    return false;
}

PortAudio::SpeakerGains PortAudio::Placement3d::Place(const Source3d&, Volume, OutputLayout)
{
    GTA2_ASSERT(false, "3D sound placed without the sound3d slice");
    return {};
}

// Kotlin builds its sound3d stub without natives: nothing to bind.
bool PortSound3d::RegisterNatives(JNIEnv*)
{
    return true;
}
