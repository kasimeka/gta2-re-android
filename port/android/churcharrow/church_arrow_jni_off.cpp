// Built instead of the church arrow natives when the feature is compiled out: Kotlin builds its stub without natives.
#include "android/natives.h"

#include <jni.h>

auto PortChurchArrow::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
