#pragma once
// The game's keyboard (dinput.cpp): DirectInput key state and events, plus the window messages a key sends. Inside
// the controls slice only; everything here runs on the game's thread.
#include <cstdint>
#include <optional>

namespace Keyboard
{
// A DirectInput scan code (DIK_*), 1..255.
struct Dik
{
    uint8_t code;
};
// A Win32 virtual-key code (VK_*).
struct Vk
{
    uint8_t code;
};
enum class KeyAction : uint8_t
{
    Down,
    Up,
};
struct KeyEvent
{
    Dik dik{};
    Vk vk{};
    KeyAction action{};
    std::optional<char16_t> typed; // the character the key types, sent as WM_CHAR with a press
};

// Updates the key's state, queues its DirectInput event and posts WM_KEYDOWN/WM_KEYUP (and WM_CHAR).
void Apply(const KeyEvent& event);
// Releases every held key (DirectInput state and events; no window messages).
void ReleaseAll();
} // namespace Keyboard
