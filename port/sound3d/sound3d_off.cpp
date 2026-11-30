// Built instead of the sound3d slice when GTA2_ENABLE_SOUND_3D=OFF: no 3D provider is offered, so the game keeps
// its 2D sound (it pans each sound itself) whatever its 3D setting says.
#include "common/jni_registry.h"
#include "sound3d/sound3d.h"

namespace PortSound3d
{
bool Available()
{
    return false;
}

PortAudio::SpeakerGains Place(const Source&, PortAudio::Volume, PortAudio::OutputLayout)
{
    return {};
}

bool RegisterNatives(JNIEnv*)
{
    return true;
}
} // namespace PortSound3d
