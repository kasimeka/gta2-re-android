#pragma once
// The game-data import slice's facade: Kotlin unpacks the game's data from its installer through these natives.
#include <jni.h>

namespace PortGameDataImport
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortGameDataImport
