// The HUD slice's facade: the HUD scale Kotlin sets and the layout maths the game's HUD patches call. The game's
// sources are gnu++17 and see only the first part.
#pragma once
#include "hud/hud_layout.h"
#include "hud/hud_text.h"

namespace PortHud
{
// The in-game HUD's size as a multiple of the game's own, 0.5 to 3 (Kotlin's HUD scale setting).
float Scale();
} // namespace PortHud

#if __cplusplus > 201703L
#include <jni.h>

namespace PortHud
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortHud
#endif
