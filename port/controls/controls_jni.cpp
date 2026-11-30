// Touch and gamepad input: key events, the on-foot analog stick, and control-mode updates to Kotlin.
//
// Keys and the stick arrive on the UI thread, which only queues them (gPending); the game's thread applies them at
// the start of each refresh, so all input state below belongs to the game's thread and takes no lock.
#include <algorithm>
#include <android/log.h>
#include <array>
#include <atomic>
#include <cmath>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

#include "Frontend.hpp"
#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "sprite.hpp"
#include "common/jni_registry.h"
#include "common/port_api.h"
#include "common/spsc_ring.h"
#include "controls/controls.h"
#include "controls/keyboard.h"
#include "rendering/controls_layer.h"

namespace
{
using Keyboard::Dik;
using Keyboard::KeyAction;
using Keyboard::KeyEvent;
using Keyboard::Vk;

constexpr const char* kClass = "com/gta2/android/controls/ControlsNative";
constexpr Dik kDikUp{0xC8};
constexpr Dik kDikDown{0xD0};
constexpr Dik kDikLeft{0xCB};
constexpr Dik kDikRight{0xCD};

// Matches ControlMode ids in Kotlin.
enum class ControlMode : int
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
struct StickSample
{
    std::optional<StickPosition> held; // none: the stick was let go
};
using InputEvent = std::variant<KeyEvent, StickSample>;

// UI-thread input waiting for the next refresh, at most. A refresh drains all of it; this holds a long stall (a
// level loading) of touches, keys and stick moves.
constexpr size_t kMaxPendingInputEvents = 256;
// Before the game's first loop slice a refresh posts at most two window messages per drained event (WM_KEYDOWN and
// WM_CHAR) and one per direction key the stick then turns (left, right, up).
static_assert(2 * kMaxPendingInputEvents + 3 < kMaxMessages);
constinit SpscRing<InputEvent, kMaxPendingInputEvents> gPending;
// Set by the UI thread when gPending was full and it dropped an event; the game's thread then releases every key,
// since the dropped event may have been a release.
constinit std::atomic<bool> gPendingOverflowed{false};

// The analog stick drives the standard direction keys.
std::optional<StickPosition> gStick;

// A direction key has two sources: the on-foot stick's synthesized turns and steps, and the overlay's own presses
// (car steering and throttle, REV). The game sees it held while either holds it, so one releasing never drops the
// other's press, as when walking forward into a car hands the stick's forward over to the overlay's throttle.
struct DirectionKey
{
    Dik dik;
    Vk vk;
    bool synth = false;
    bool pressed = false;
    bool sent = false;
};
std::array<DirectionKey, 4> gDirections = {{{kDikLeft, Vk{0x25}}, {kDikRight, Vk{0x27}}, {kDikUp, Vk{0x26}}, {kDikDown, Vk{0x28}}}};

constexpr bool HeldBy(const DirectionKey& k)
{
    return k.synth || k.pressed;
}

DirectionKey* DirectionOf(Dik dik)
{
    const auto it = std::ranges::find(gDirections, dik.code, [](const DirectionKey& k) { return k.dik.code; });
    return it == gDirections.end() ? nullptr : &*it;
}

// Sends the key's combined state to the game when it changed.
void Sync(DirectionKey& k)
{
    if (HeldBy(k) != k.sent)
    {
        k.sent = HeldBy(k);
        Keyboard::Apply({k.dik, k.vk, k.sent ? KeyAction::Down : KeyAction::Up, std::nullopt});
    }
}

jclass gControlsClass = nullptr;
jmethodID gOnControlModeChanged = nullptr;
int gLastSentMode = -1;

Ped* LocalPlayerPed()
{
    if (!gGame_0x40_67E008 || !gGame_0x40_67E008->field_38_local_player)
    {
        return nullptr;
    }
    return gGame_0x40_67E008->field_38_local_player->field_2C4_player_ped;
}

ControlMode CurrentControlMode()
{
    if (gFrontend_67DC84 && (gFrontend_67DC84->field_110_state == FrontendState::User_Typing_New_Player_Name_3 ||
                             gFrontend_67DC84->field_110_state == FrontendState::User_Typing_Password_5))
    {
        return ControlMode::TextEntry;
    }
    if (!gGame_0x40_67E008)
    {
        return ControlMode::Menu;
    }
    const Ped* ped = LocalPlayerPed();
    return (ped && ped->field_16C_car != nullptr) ? ControlMode::InCar : ControlMode::OnFoot;
}

void SetSynthDirs(bool left, bool right, bool up)
{
    const std::array<std::pair<Dik, bool>, 3> wanted = {{{kDikLeft, left}, {kDikRight, right}, {kDikUp, up}}};
    for (const auto& [dik, held] : wanted)
    {
        DirectionKey& k = *DirectionOf(dik);
        k.synth = held;
        Sync(k);
    }
}

bool ReverseHeld()
{
    return DirectionOf(kDikDown)->pressed;
}

int WrapAngle(int angle)
{
    const int wrapped = angle % 1440;
    return wrapped < 0 ? wrapped + 1440 : wrapped;
}

void UpdateStick()
{
    if (!gStick || hypotf(gStick->x, gStick->y) < 0.20f)
    {
        SetSynthDirs(false, false, false);
        return;
    }
    const StickPosition stick = *gStick;

    Ped* ped = LocalPlayerPed();
    if (ped && ped->field_16C_car == nullptr && ped->field_168_game_object && ped->field_168_game_object->field_80_sprite_ptr)
    {
        // On foot: turn toward the stick angle and walk forward.
        // Ang16: 0..1439, CCW: 0 = South (down), 360 = East (right), 720 = North (up), 1080 = West (left)
        const float rad = atan2f(stick.x, stick.y);
        const int target = WrapAngle(static_cast<int>(roundf(rad * (720.0f / 3.14159265f))));
        const int cur = WrapAngle(static_cast<int>(ped->field_168_game_object->field_80_sprite_ptr->field_0_rotation.rValue));

        int diff = target - cur;
        if (diff > 720)
        {
            diff -= 1440;
        }
        if (diff < -720)
        {
            diff += 1440;
        }

        constexpr int kTurnDeadzone = 40; // ~10 degrees
        SetSynthDirs(diff > kTurnDeadzone, diff < -kTurnDeadzone, !ReverseHeld() && diff > -360 && diff < 360);
        return;
    }
    // In a car or a menu: horizontal steering only; GO and REV handle throttle.
    SetSynthDirs(stick.x < -0.25f, stick.x > 0.25f, false);
}

void ApplyKey(const KeyEvent& event)
{
    if (DirectionKey* k = DirectionOf(event.dik))
    {
        k->pressed = event.action == KeyAction::Down;
        Sync(*k);
        return;
    }
    Keyboard::Apply(event);
}

void Apply(const InputEvent& event)
{
    std::visit(
        [](const auto& e) {
            using E = std::decay_t<decltype(e)>;
            if constexpr (std::is_same_v<E, KeyEvent>)
            {
                ApplyKey(e);
            }
            else
            {
                static_assert(std::is_same_v<E, StickSample>);
                gStick = e.held;
            }
        },
        event);
}

void DiscardPending()
{
    while (gPending.TryPop())
    {
    }
}

void ReleaseAll()
{
    DiscardPending();
    gStick.reset();
    for (DirectionKey& k : gDirections)
    {
        k = {k.dik, k.vk};
    }
    Keyboard::ReleaseAll();
}

void DrainPending()
{
    while (const std::optional<InputEvent> event = gPending.TryPop())
    {
        Apply(*event);
    }
    if (gPendingOverflowed.exchange(false, std::memory_order_acquire))
    {
        __android_log_print(ANDROID_LOG_WARN, "GTA2_INPUT",
                            "input queue was full (kMaxPendingInputEvents = %zu): every key released",
                            kMaxPendingInputEvents);
        ReleaseAll();
    }
}

// UI thread.
void Queue(const InputEvent& event)
{
    if (!gPending.TryPush(event) && !gPendingOverflowed.exchange(true, std::memory_order_release))
    {
        __android_log_print(ANDROID_LOG_WARN, "GTA2_INPUT",
                            "input queue full (kMaxPendingInputEvents = %zu): dropping input until the game catches up",
                            kMaxPendingInputEvents);
    }
}

// Kotlin's key codes (InputMapper, TextKeys) are byte-sized DIK and VK codes and ASCII characters; 0 means none.
KeyEvent ParseKey(jint scancode, jint vk, jboolean down, jint ch)
{
    GTA2_ASSERT(scancode > 0 && scancode <= 0xFF, "scan code %d is not a DIK code", scancode);
    GTA2_ASSERT(vk >= 0 && vk <= 0xFF, "virtual key %d is not a VK code", vk);
    GTA2_ASSERT(ch >= 0 && ch <= 0xFFFF, "character %d is not UTF-16", ch);
    return {Dik{static_cast<uint8_t>(scancode)}, Vk{static_cast<uint8_t>(vk)}, down ? KeyAction::Down : KeyAction::Up,
            ch ? std::optional<char16_t>(static_cast<char16_t>(ch)) : std::nullopt};
}

void SetKey(JNIEnv*, jobject, jint scancode, jint vk, jboolean down, jint ch)
{
    Queue(ParseKey(scancode, vk, down, ch));
}

void SetStick(JNIEnv*, jobject, jfloat dx, jfloat dy, jboolean active)
{
    Queue(StickSample{active ? std::optional<StickPosition>(StickPosition{dx, dy}) : std::nullopt});
}

// Game thread (Kotlin posts it with GameThread.post).
void ReleaseAllKeysNative(JNIEnv*, jobject)
{
    ReleaseAll();
}

// The touch controls' look, drawn by the renderer over the game (rendering/controls_layer.h). GL thread.
void SetControlsLayer(JNIEnv* env, jobject, jobject directBuffer, jint width, jint height)
{
    gta2_gl_set_controls_layer(env->GetDirectBufferAddress(directBuffer), width, height);
}

void SetControlsPressedLayer(JNIEnv* env, jobject, jobject directBuffer, jint left, jint top, jint width, jint height,
                             jfloatArray boxes, jint count, jint pressedMask)
{
    std::array<jfloat, 4 * kMaxControlButtons> kept{};
    const jint floats = std::clamp(count, 0, kMaxControlButtons) * 4;
    env->GetFloatArrayRegion(boxes, 0, floats, kept.data());
    gta2_gl_set_controls_pressed_layer(env->GetDirectBufferAddress(directBuffer), left, top, width, height, kept.data(),
                                       count, static_cast<uint32_t>(pressedMask));
}

void ClearControlsPressedLayer(JNIEnv*, jobject)
{
    gta2_gl_clear_controls_pressed_layer();
}

// What is held: any thread, on every touch.
void SetControlsPressed(JNIEnv*, jobject, jint mask)
{
    gta2_gl_set_controls_pressed(static_cast<uint32_t>(mask));
}

void SetControlsKnob(JNIEnv*, jobject, jfloat cx, jfloat cy, jfloat r, jint argb)
{
    gta2_gl_set_controls_knob(cx, cy, r, static_cast<uint32_t>(argb));
}

void HideControlsKnob(JNIEnv*, jobject)
{
    gta2_gl_hide_controls_knob();
}
} // namespace

namespace PortControls
{
void BeforeFrame()
{
    DrainPending();
    UpdateStick();
}

void ReleaseAllKeys()
{
    ReleaseAll();
}

void AfterFrame(JNIEnv* env)
{
    const int mode = static_cast<int>(CurrentControlMode());
    if (!gControlsClass || !gOnControlModeChanged || mode == gLastSentMode)
    {
        return;
    }
    gLastSentMode = mode;
    env->CallStaticVoidMethod(gControlsClass, gOnControlModeChanged, static_cast<jint>(mode));
}

void ResendControlMode()
{
    gLastSentMode = -1;
}

bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setKey", "(IIZI)V", reinterpret_cast<void*>(SetKey)},
        {"releaseAllKeys", "()V", reinterpret_cast<void*>(ReleaseAllKeysNative)},
        {"setStick", "(FFZ)V", reinterpret_cast<void*>(SetStick)},
        {"setControlsLayer", "(Ljava/nio/ByteBuffer;II)V", reinterpret_cast<void*>(SetControlsLayer)},
        {"setControlsPressedLayer", "(Ljava/nio/ByteBuffer;IIII[FII)V", reinterpret_cast<void*>(SetControlsPressedLayer)},
        {"clearControlsPressedLayer", "()V", reinterpret_cast<void*>(ClearControlsPressedLayer)},
        {"setControlsPressed", "(I)V", reinterpret_cast<void*>(SetControlsPressed)},
        {"setControlsKnob", "(FFFI)V", reinterpret_cast<void*>(SetControlsKnob)},
        {"hideControlsKnob", "()V", reinterpret_cast<void*>(HideControlsKnob)},
    };
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gControlsClass = Jni::GlobalClass(env, kClass);
    gOnControlModeChanged = gControlsClass ? env->GetStaticMethodID(gControlsClass, "onControlModeChanged", "(I)V") : nullptr;
    return gOnControlModeChanged != nullptr;
}
} // namespace PortControls
