// Built instead of the sound3d slice when GTA2_ENABLE_SOUND_3D=OFF: no 3D provider is offered, so the game keeps
// its 2D sound (it pans each sound itself) whatever its 3D setting says.
#include "sound3d/sound3d.h"

namespace PortSound3d
{
std::optional<PortAudio::Placer> Placer()
{
    return std::nullopt;
}

bool RegisterNatives(JNIEnv*)
{
    return true;
}
} // namespace PortSound3d
