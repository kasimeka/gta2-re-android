#pragma once
// The settings slice's facade: the game's registry settings for the slices that start the game, and the frontend's
// way into the settings screen. The game's sources are gnu++17 and see only the first part.

namespace PortSettings
{
// The player picked the settings entry in the frontend (03-android patch, Start_GTA2Manager_5E4DE0): the game pauses
// and Kotlin opens the settings screen.
void OpenGameSettings();
// Writes the port's defaults where the game reads them; before the game starts, on the game's thread.
void SeedRegistryDefaults();
} // namespace PortSettings

#if __cplusplus > 201703L
#include <jni.h>

namespace PortSettings
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSettings
#endif
