// Built instead of the lighting slice's sources when GTA2_ENABLE_FANCY_LIGHTING=OFF: the 04-lighting patch leaves its
// hooks out, so the game lights the map as the original.
#include "lighting/lighting.hpp"
#include <jni.h>

// Kotlin builds its lighting stub without natives: nothing to bind.
auto PortLighting::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
