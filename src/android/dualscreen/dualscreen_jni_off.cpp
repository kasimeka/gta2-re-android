// Built instead of the dual-screen natives when the feature is compiled out: no HUD to report, and Kotlin builds its
// stub without natives.
#include "android/natives.h"

#include <jni.h>

namespace PortDualScreen
{
void AfterFrame(JNIEnv* /*unused*/)
{
}

void ResendHudContent()
{
}

auto RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
} // namespace PortDualScreen
