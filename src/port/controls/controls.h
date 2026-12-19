#pragma once
// The controls slice's facade: input the platform queues from any thread, and the per-frame hooks the game loop calls
// around each engine slice. The touch controls' GPU layer is the renderer's overlay (PortRendering::Overlay, defined in
// controls_layer.cpp).
#include <cstdint>
#include <optional>

#include "controls/keyboard.h"

namespace PortControls
{
// What the player controls; matches ControlMode ids in Kotlin.
enum class ControlMode : uint8_t
{
    Menu = 0,
    OnFoot = 1,
    InCar = 2,
    TextEntry = 3, // the frontend wants typed text (a new player's name, a password)
};

// Where the stick's knob sits, each axis -1..1.
struct StickPosition
{
    float x;
    float y;
};

// UI thread: queued until the game's thread applies it in BeforeFrame.
void QueueKey(const Keyboard::KeyEvent& event);
// UI thread: none when the stick was let go.
void QueueStick(std::optional<StickPosition> held);
// UI thread: a character from the system keyboard, typed as the key that types it in the game's keyboard layout.
void QueueTyped(char16_t character);

// Applies the queued keys and stick moves, then turns the analog stick into the game's direction keys, before the
// engine reads input.
void BeforeFrame();
// Releases every key and the stick, dropping input still queued, e.g. when the game pauses. Game thread.
void ReleaseAllKeys();
// The mode for what the game shows now. Game thread.
ControlMode CurrentMode();
} // namespace PortControls
