// Built instead of the 3D sound natives when the feature is compiled out: Kotlin builds its stub without natives.
#include "android/natives.h"

#include <jni.h>

auto PortSound3d::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
