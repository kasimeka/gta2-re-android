// Built instead of the pause map's natives when the radar is compiled out: Kotlin builds its stub without natives, and
// nothing is reported.
#include "android/natives.h"

#include <jni.h>

void PortRadarMap::AfterFrame(JNIEnv* /*unused*/)
{
}

void PortRadarMap::ResendShown()
{
}

auto PortRadarMap::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
