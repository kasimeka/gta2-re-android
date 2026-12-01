// Built instead of the spawn-distance slice when GTA2_ENABLE_SPAWN_DISTANCE=OFF: the patch leaves its hook out, so cars
// and peds spawn at the original distance.
#include "spawndistance/spawn_distance.h"
#include <jni.h>

// Kotlin builds its spawn-distance stub without natives: nothing to bind.
auto PortSpawnDistance::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
