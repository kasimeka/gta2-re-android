// Built instead of the radar natives when the feature is compiled out: Kotlin builds its stub without natives.
#include "android/natives.h"

#include <jni.h>

auto PortRadar::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
