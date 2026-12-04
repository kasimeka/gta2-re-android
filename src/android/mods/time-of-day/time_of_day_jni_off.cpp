// Built instead of the time of day natives when the slice is compiled out: Kotlin builds its stub without natives.
#include "android/natives.h"

#include <jni.h>

auto PortTimeOfDay::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
