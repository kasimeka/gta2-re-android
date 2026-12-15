#include "android/natives.h"

namespace PortMultiplayer
{

bool RegisterNatives(JNIEnv* /*env*/)
{
    return true;
}

bool HasPendingWelcome()
{
    return false;
}

void ApplyPendingWelcome()
{
}

void PollFrame(uint32_t /*buttons*/)
{
}
void OnExitGame()
{
}

} // namespace PortMultiplayer
