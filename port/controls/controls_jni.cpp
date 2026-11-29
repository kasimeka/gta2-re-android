// Touch and gamepad input: key events, the on-foot analog stick, and control-mode updates to Kotlin.
#include <cmath>

#include "Game.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "sprite.hpp"
#include "common/jni_registry.h"
#include "controls/controls.h"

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
};

// Analog stick state; it drives the standard direction keys.
float gStickX = 0.0f;
float gStickY = 0.0f;
bool gStickActive = false;
bool gReverseHeld = false;
bool gSynthLeft = false;
bool gSynthRight = false;
bool gSynthUp = false;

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
    if (!gGame_0x40_67E008)
    {
        return ControlMode::Menu;
    }
    const Ped* ped = LocalPlayerPed();
    return (ped && ped->field_16C_car != nullptr) ? ControlMode::InCar : ControlMode::OnFoot;
}

void SetSynthKey(bool& held, bool want, int dik, int vk)
{
    if (held != want)
    {
        held = want;
        gta2_port_key(dik, vk, want ? 1 : 0, 0);
    }
}

void SetSynthDirs(bool left, bool right, bool up)
{
    SetSynthKey(gSynthLeft, left, kDikLeft, 0x25);
    SetSynthKey(gSynthRight, right, kDikRight, 0x27);
    SetSynthKey(gSynthUp, up, kDikUp, 0x26);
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
        SetSynthDirs(diff > kTurnDeadzone, diff < -kTurnDeadzone, !gReverseHeld && diff > -360 && diff < 360);
        return;
    }
    // In a car or a menu: horizontal steering only; GO and REV handle throttle.
    SetSynthDirs(gStickX < -0.25f, gStickX > 0.25f, false);
}

void SetKey(JNIEnv*, jobject, jint scancode, jint vk, jboolean down, jint ch)
{
    if (scancode == kDikDown)
    {
        gReverseHeld = (down != 0);
    }
    gta2_port_key(scancode, vk, down ? 1 : 0, ch);
}

void ReleaseAllKeys(JNIEnv*, jobject)
{
    gStickActive = false;
    gReverseHeld = false;
    gSynthLeft = gSynthRight = gSynthUp = false;
    gta2_port_release_all_keys();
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
