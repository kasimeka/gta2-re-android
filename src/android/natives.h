#pragma once
// Each slice's JNI registrar (src/android/<slice>), bound by JNI_OnLoad (jni_onload.cpp), and the Android hooks the
// game's thread calls after each refresh.
#include <jni.h>

namespace PortGame
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortGame
namespace PortRendering
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortRendering
namespace PortBirdsEyeCamera
{
// Binds nothing when the slice is compiled out, as do the other optional features' registrars.
bool RegisterNatives(JNIEnv* env);
} // namespace PortBirdsEyeCamera
namespace PortChurchArrow
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortChurchArrow
namespace PortRadar
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortRadar
namespace PortRadarMap
{
bool RegisterNatives(JNIEnv* env);
// Tells Kotlin when the pause map appears or goes. Game thread, after each frame.
void AfterFrame(JNIEnv* env);
// Forces the next AfterFrame to report it, e.g. to a new activity.
void ResendShown();
} // namespace PortRadarMap
namespace PortSpawnDistance
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSpawnDistance
namespace PortMultiplayer
{
bool RegisterNatives(JNIEnv* env);
void PollFrame(uint32_t buttons);
bool HasPendingWelcome();
void ApplyPendingWelcome();
} // namespace PortMultiplayer
namespace PortInterp
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortInterp
namespace PortHud
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortHud
namespace PortDualScreen
{
bool RegisterNatives(JNIEnv* env);
// After each refresh: tells Kotlin when the HUD's measured extents moved.
void AfterFrame(JNIEnv* env);
// Forces the next AfterFrame to report the extents again, e.g. to a new activity.
void ResendHudContent();
} // namespace PortDualScreen
namespace PortLighting
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortLighting
namespace PortTimeOfDay
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortTimeOfDay
namespace PortSound
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSound
namespace PortSound3d
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSound3d
namespace PortControls
{
bool RegisterNatives(JNIEnv* env);
// After each refresh: tells Kotlin when the player switches between menu, on foot, in a car and typing.
void AfterFrame(JNIEnv* env);
// Forces the next AfterFrame to report the mode again, e.g. after a new GL surface or to a new activity.
void ResendControlMode();
} // namespace PortControls
namespace PortGameDataImport
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortGameDataImport
namespace PortSettings
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSettings
