// Built instead of the sound3d slice when GTA2_ENABLE_SOUND_3D=OFF: no 3D provider is offered, so the game keeps
// its 2D sound (it pans each sound itself) whatever its 3D setting says.
#include "sound/sound.h"
#include "sound3d/sound3d.h"
#include <jni.h>

auto PortAudio::Placement3d::Available() -> bool
{
    return false;
}

auto PortAudio::Placement3d::Place(const Source3d& /*unused*/, Volume /*unused*/, OutputLayout /*unused*/)
    -> PortAudio::SpeakerGains
{
    GTA2_ASSERT(false, "3D sound placed without the sound3d slice");
    return {};
}

// Kotlin builds its sound3d stub without natives: nothing to bind.
auto PortSound3d::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
