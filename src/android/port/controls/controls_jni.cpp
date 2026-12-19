// Natives of com.gta2.android.port.controls: keys and the stick from the UI thread, the touch controls' look for the
// renderer, and the control mode reported back to Kotlin after each refresh.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "controls/controls.h"
#include "gl/controls_layer.h"
#include "controls/keyboard.h"

#include <jni.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "common/gta2_assert.h"

namespace
{
using Keyboard::Dik;
using Keyboard::KeyAction;
using Keyboard::KeyEvent;
using Keyboard::Vk;
using PortControls::ControlMode;

constexpr const char* kClass = "com/gta2/android/port/controls/ControlsNative";

jclass gControlsClass = nullptr;
jmethodID gOnControlModeChanged = nullptr;
// None until the first report and after ResendControlMode.
std::optional<ControlMode> gLastSentMode;

// Kotlin's key codes (InputMapper, TextKeys) are byte-sized DIK and VK codes and ASCII characters; 0 means none.
auto ParseKey(jint scancode, jint virtualKey, jboolean down, jint character) -> KeyEvent
{
    GTA2_ASSERT(scancode > 0 && scancode <= 0xFF, "scan code %d is not a DIK code", scancode);
    GTA2_ASSERT(virtualKey >= 0 && virtualKey <= 0xFF, "virtual key %d is not a VK code", virtualKey);
    GTA2_ASSERT(character >= 0 && character <= 0xFFFF, "character %d is not UTF-16", character);
    return {.dik = Dik{static_cast<uint8_t>(scancode)},
            .vk = Vk{static_cast<uint8_t>(virtualKey)},
            .action = (down != 0U) ? KeyAction::Down : KeyAction::Up,
            .typed = (character != 0) ? std::optional<char16_t>(static_cast<char16_t>(character)) : std::nullopt};
}

void SetKey(JNIEnv* /*unused*/, jobject /*unused*/, jint scancode, jint virtualKey, jboolean down, jint character)
{
    PortControls::QueueKey(ParseKey(scancode, virtualKey, down, character));
}

void TypeChar(JNIEnv* /*unused*/, jobject /*unused*/, jchar character)
{
    PortControls::QueueTyped(static_cast<char16_t>(character));
}

void SetStick(JNIEnv* /*unused*/, jobject /*unused*/, jfloat dx, jfloat dy, jboolean active)
{
    PortControls::QueueStick((active != 0U) ? std::optional<PortControls::StickPosition>({.x = dx, .y = dy})
                                            : std::nullopt);
}

// Game thread (Kotlin posts it with GameThread.post).
void ReleaseAllKeysNative(JNIEnv* /*unused*/, jobject /*unused*/)
{
    PortControls::ReleaseAllKeys();
}

// The touch controls' look, drawn by the renderer over the game (controls_layer.h). GL thread.
void SetControlsLayer(JNIEnv* env, jobject /*unused*/, jobject directBuffer, jint width, jint height)
{
    ControlsLayer::SetReleased(env->GetDirectBufferAddress(directBuffer), width, height);
}

void SetControlsPressedLayer(JNIEnv* env, jobject /*unused*/, jobject directBuffer, jint left, jint top, jint width,
                             jint height, jfloatArray boxes, jint count, jint pressedMask)
{
    GTA2_ASSERT(count > 0 && count <= kMaxControlButtons, "button count %d outside 1..kMaxControlButtons", count);
    const jint floats = count * 4;
    GTA2_ASSERT(env->GetArrayLength(boxes) >= floats, "button boxes hold fewer than %d floats", floats);
    std::array<jfloat, static_cast<size_t>(4 * kMaxControlButtons)> kept{};
    env->GetFloatArrayRegion(boxes, 0, floats, kept.data());
    if (env->ExceptionCheck() != 0U)
    {
        return; // the pending exception surfaces in Kotlin when this returns
    }
    ControlsLayer::SetPressedLayer(env->GetDirectBufferAddress(directBuffer), left, top, width, height, kept.data(),
                                   count, static_cast<uint32_t>(pressedMask));
}

void ClearControlsPressedLayer(JNIEnv* /*unused*/, jobject /*unused*/)
{
    ControlsLayer::ClearPressedLayer();
}

// What is held: any thread, on every touch.
void SetControlsPressed(JNIEnv* /*unused*/, jobject /*unused*/, jint mask)
{
    ControlsLayer::SetPressed(static_cast<uint32_t>(mask));
}

void SetControlsKnob(JNIEnv* /*unused*/, jobject /*unused*/, jfloat cx, jfloat cy, jfloat r, jint argb)
{
    ControlsLayer::SetKnob(cx, cy, r, static_cast<uint32_t>(argb));
}

void HideControlsKnob(JNIEnv* /*unused*/, jobject /*unused*/)
{
    ControlsLayer::HideKnob();
}
} // namespace

namespace PortControls
{
void AfterFrame(JNIEnv* env)
{
    const ControlMode mode = CurrentMode();
    if ((gControlsClass == nullptr) || (gOnControlModeChanged == nullptr) || mode == gLastSentMode)
    {
        return;
    }
    gLastSentMode = mode;
    const jint modeId = static_cast<jint>(mode);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): JNI's Call*Method takes C varargs
    env->CallStaticVoidMethod(gControlsClass, gOnControlModeChanged, modeId);
    if (env->ExceptionCheck() != 0U)
    {
        env->ExceptionDescribe();
        GTA2_ASSERT(false, "ControlsNative.onControlModeChanged(%d) threw", modeId);
    }
}

void ResendControlMode()
{
    gLastSentMode.reset();
}
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setKey", "(IIZI)V", SetKey),
        Jni::Native("typeChar", "(C)V", TypeChar),
        Jni::Native("releaseAllKeys", "()V", ReleaseAllKeysNative),
        Jni::Native("setStick", "(FFZ)V", SetStick),
        Jni::Native("setControlsLayer", "(Ljava/nio/ByteBuffer;II)V", SetControlsLayer),
        Jni::Native("setControlsPressedLayer", "(Ljava/nio/ByteBuffer;IIII[FII)V", SetControlsPressedLayer),
        Jni::Native("clearControlsPressedLayer", "()V", ClearControlsPressedLayer),
        Jni::Native("setControlsPressed", "(I)V", SetControlsPressed),
        Jni::Native("setControlsKnob", "(FFFI)V", SetControlsKnob),
        Jni::Native("hideControlsKnob", "()V", HideControlsKnob),
    });
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gControlsClass = Jni::GlobalClass(env, kClass);
    gOnControlModeChanged =
        (gControlsClass != nullptr) ? env->GetStaticMethodID(gControlsClass, "onControlModeChanged", "(I)V") : nullptr;
    return gOnControlModeChanged != nullptr;
}
} // namespace PortControls
