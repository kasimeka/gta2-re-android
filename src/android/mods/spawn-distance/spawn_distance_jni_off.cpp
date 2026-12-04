// Built instead of the spawn-distance natives when the feature is compiled out: Kotlin builds its stub without natives.
#include "android/natives.h"

#include <jni.h>

auto PortSpawnDistance::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
