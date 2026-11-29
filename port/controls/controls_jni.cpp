// Touch and gamepad input: key events, the on-foot analog stick, and control-mode updates to Kotlin.
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <utility>

#include "Frontend.hpp"
#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "sprite.hpp"
#include "common/jni_registry.h"
#include "controls/controls.h"
#include "rendering/controls_layer.h"

extern "C" void gta2_port_key(int scancode, int vk, int down, int ch);
extern "C" void gta2_port_release_all_keys();

namespace
{
constexpr const char* kClass = "com/gta2/android/controls/ControlsNative";
constexpr int kDikUp = 0xC8;
constexpr int kDikDown = 0xD0;
constexpr int kDikLeft = 0xCB;
constexpr int kDikRight = 0xCD;

// Matches ControlMode ids in Kotlin.
enum class ControlMode : int
{
    Menu = 0,
    OnFoot = 1,
    InCar = 2,
    TextEntry = 3, // the frontend wants typed text (a new player's name, a password)
};

// Analog stick state; it drives the standard direction keys.
float gStickX = 0.0f;
float gStickY = 0.0f;
bool gStickActive = false;

// A direction key has two sources: the on-foot stick's synthesized turns and steps, and the overlay's own presses
// (car steering and throttle, REV). The game sees it held while either holds it, so one releasing never drops the
// other's press, as when walking forward into a car hands the stick's forward over to the overlay's throttle.
struct DirectionKey
{
    int dik;
    int vk;
    bool synth = false;
    bool pressed = false;
    bool sent = false;
};
std::array<DirectionKey, 4> gDirections = {{{kDikLeft, 0x25}, {kDikRight, 0x27}, {kDikUp, 0x26}, {kDikDown, 0x28}}};
// Touches arrive on the UI thread, the stick is turned into keys on the GL thread.
std::mutex gDirectionsMu;

constexpr bool HeldBy(const DirectionKey& k)
{
    return k.synth || k.pressed;
}

DirectionKey* DirectionOf(int dik)
{
    const auto it = std::find_if(gDirections.begin(), gDirections.end(), [dik](const DirectionKey& k) { return k.dik == dik; });
    return it == gDirections.end() ? nullptr : &*it;
}

// Sends the key's combined state to the game when it changed.
void Sync(DirectionKey& k)
{
    if (HeldBy(k) != k.sent)
    {
        k.sent = HeldBy(k);
        gta2_port_key(k.dik, k.vk, k.sent ? 1 : 0, 0);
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
    std::lock_guard<std::mutex> lk(gDirectionsMu);
    const std::array<std::pair<int, bool>, 3> wanted = {{{kDikLeft, left}, {kDikRight, right}, {kDikUp, up}}};
    for (const auto& [dik, held] : wanted)
    {
        DirectionKey& k = *DirectionOf(dik);
        k.synth = held;
        Sync(k);
    }
}

bool ReverseHeld()
{
    std::lock_guard<std::mutex> lk(gDirectionsMu);
    return DirectionOf(kDikDown)->pressed;
}

int WrapAngle(int angle)
{
    const int wrapped = angle % 1440;
    return wrapped < 0 ? wrapped + 1440 : wrapped;
}

void UpdateStick()
{
    const float mag = sqrtf(gStickX * gStickX + gStickY * gStickY);
    if (!gStickActive || mag < 0.20f)
    {
        SetSynthDirs(false, false, false);
        return;
    }

    Ped* ped = LocalPlayerPed();
    if (ped && ped->field_16C_car == nullptr && ped->field_168_game_object && ped->field_168_game_object->field_80_sprite_ptr)
    {
        // On foot: turn toward the stick angle and walk forward.
        // Ang16: 0..1439, CCW: 0 = South (down), 360 = East (right), 720 = North (up), 1080 = West (left)
        const float rad = atan2f(gStickX, gStickY);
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
    SetSynthDirs(gStickX < -0.25f, gStickX > 0.25f, false);
}

void SetKey(JNIEnv*, jobject, jint scancode, jint vk, jboolean down, jint ch)
{
    {
        std::lock_guard<std::mutex> lk(gDirectionsMu);
        if (DirectionKey* k = DirectionOf(scancode))
        {
            k->pressed = down != 0;
            Sync(*k);
            return;
        }
    }
    gta2_port_key(scancode, vk, down ? 1 : 0, ch);
}

void ReleaseAllKeys(JNIEnv*, jobject)
{
    gStickActive = false;
    {
        std::lock_guard<std::mutex> lk(gDirectionsMu);
        for (DirectionKey& k : gDirections)
        {
            k = {k.dik, k.vk};
        }
    }
    gta2_port_release_all_keys();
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

void SetStick(JNIEnv*, jobject, jfloat dx, jfloat dy, jboolean active)
{
    gStickX = dx;
    gStickY = dy;
    gStickActive = (active != 0);
}
} // namespace

namespace PortControls
{
void BeforeFrame()
{
    UpdateStick();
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
        {"releaseAllKeys", "()V", reinterpret_cast<void*>(ReleaseAllKeys)},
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
