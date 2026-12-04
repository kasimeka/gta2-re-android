// Built instead of the bird's-eye camera natives when the feature is compiled out: Kotlin builds its stub without
// natives.
#include "android/natives.h"

#include <jni.h>

auto PortBirdsEyeCamera::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
