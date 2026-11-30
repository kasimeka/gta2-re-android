// Built instead of the lighting slice's sources when GTA2_ENABLE_FANCY_LIGHTING=OFF: the 04-lighting patch leaves its
// hooks out, so the game lights the map as the original.
#include "lighting/lighting.hpp"

// Kotlin builds its lighting stub without natives: nothing to bind.
bool PortLighting::RegisterNatives(JNIEnv*)
{
    return true;
}
