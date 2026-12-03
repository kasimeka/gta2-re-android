// Built instead of the lighting natives when the feature is compiled out: Kotlin builds its stub without natives.
#include "android/natives.h"

#include <jni.h>

auto PortLighting::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
