// Touch and gamepad input: key events, the on-foot analog stick, and control-mode updates to Kotlin.
//
// Keys and the stick arrive on the UI thread, which only queues them (gPending); the game's thread applies them at
// the start of each refresh, so all input state below belongs to the game's thread and takes no lock.
#include <android/log.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <jni.h>
#include <numbers>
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
#include "controls/controls_layer.h"
#include "controls/keyboard.h"

namespace
{
using Keyboard::Dik;
using Keyboard::KeyAction;
using Keyboard::KeyEvent;
using Keyboard::Vk;

constexpr const char* kClass = "com/gta2/android/controls/ControlsNative";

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

enum class Direction : uint8_t
{
    Left,
    Right,
    Up,
    Down,
};
constexpr size_t kDirections = 4;

struct DirectionCodes
{
    Dik dik;
    Vk vk;
};
constexpr std::array<DirectionCodes, kDirections> kDirectionCodes = {{
    {.dik = Dik{0xCB}, .vk = Vk{0x25}}, // Left
    {.dik = Dik{0xCD}, .vk = Vk{0x27}}, // Right
    {.dik = Dik{0xC8}, .vk = Vk{0x26}}, // Up
    {.dik = Dik{0xD0}, .vk = Vk{0x28}}, // Down
}};

constexpr auto CodesOf(Direction d) -> DirectionCodes
{
    return kDirectionCodes[static_cast<size_t>(d)];
}

constexpr auto DirectionOf(Dik dik) -> std::optional<Direction>
{
    switch (dik.code)
    {
    case 0xCB:
        return Direction::Left;
    case 0xCD:
        return Direction::Right;
    case 0xC8:
        return Direction::Up;
    case 0xD0:
        return Direction::Down;
    default:
        return std::nullopt;
    }
}

constexpr auto DirectionTableAgrees() -> bool
{
    for (const Direction d : {Direction::Left, Direction::Right, Direction::Up, Direction::Down})
    {
        if (DirectionOf(CodesOf(d).dik) != d)
        {
            return false;
        }
    }
    return true;
}
static_assert(DirectionTableAgrees(), "DirectionOf and kDirectionCodes disagree");

// A direction key has two sources: the on-foot stick's synthesized turns and steps, and the overlay's own presses
// (car steering and throttle, REV). The game sees it held while either holds it, so one releasing never drops the
// other's press, as when walking forward into a car hands the stick's forward over to the overlay's throttle.
struct DirectionKey
{
    bool synth = false;
    bool pressed = false;
    bool sent = false;
};
std::array<DirectionKey, kDirections> gDirections{};

auto StateOf(Direction d) -> DirectionKey&
{
    return gDirections[static_cast<size_t>(d)];
}

constexpr auto HeldBy(const DirectionKey& k) -> bool
{
    return k.synth || k.pressed;
}

// Sends the key's combined state to the game when it changed.
void Sync(Direction d)
{
    DirectionKey& k = StateOf(d);
    if (HeldBy(k) != k.sent)
    {
        k.sent = HeldBy(k);
        const DirectionCodes codes = CodesOf(d);
        Keyboard::Apply({.dik = codes.dik,
                         .vk = codes.vk,
                         .action = k.sent ? KeyAction::Down : KeyAction::Up,
                         .typed = std::nullopt});
    }
}

// The game's Ang16 units, counter-clockwise: 0 South (down), 360 East (right), 720 North (up), 1080 West (left).
constexpr int kFullTurn = 1440;
constexpr int kHalfTurn = kFullTurn / 2;
constexpr int kQuarterTurn = kFullTurn / 4;

// An angle in Ang16 units, 0..kFullTurn-1; Wrap is the only way to make one.
class Heading
{
  public:
    static constexpr auto Wrap(int angle) -> Heading
    {
        const int wrapped = angle % kFullTurn;
        return Heading{wrapped < 0 ? wrapped + kFullTurn : wrapped};
    }

    [[nodiscard]] constexpr auto Value() const -> int
    {
        return value;
    }

  private:
    constexpr explicit Heading(int wrapped) : value(wrapped)
    {
    }

    int value;
};
static_assert(Heading::Wrap(-1).Value() == kFullTurn - 1 && Heading::Wrap(kFullTurn).Value() == 0);

// The turn from one heading to another, -kHalfTurn..kHalfTurn; positive is counter-clockwise.
constexpr auto WrapSigned(Heading from, Heading to) -> int
{
    const int diff = to.Value() - from.Value();
    return diff > kHalfTurn ? diff - kFullTurn : diff < -kHalfTurn ? diff + kFullTurn : diff;
}
static_assert(WrapSigned(Heading::Wrap(10), Heading::Wrap(-10)) == -20 &&
              WrapSigned(Heading::Wrap(0), Heading::Wrap(kHalfTurn)) == kHalfTurn);

// Knob travel, as a share of the stick's radius, below which the stick counts as let go.
constexpr float kStickDeadzone = 0.20F;
// Horizontal knob travel before a car or menu steers.
constexpr float kSteerDeadzone = 0.25F;
// About 10 degrees: closer than this to the stick's angle, on foot, the player stops turning.
constexpr int kTurnDeadzone = 40;
// On foot, the player walks forward while facing within this of the stick's angle.
constexpr int kWalkCone = kQuarterTurn;

enum class Steer : uint8_t
{
    None,
    Left,
    Right,
};
enum class Reverse : uint8_t
{
    Released,
    Held,
};
// The direction keys the stick holds: one turn, and Up to walk.
struct StickKeys
{
    Steer steer;
    bool forward;
};

// On foot (`facing` is the player's heading) the stick turns the player toward its angle and walks forward, unless
// the overlay's REV holds reverse; in a car or a menu it only steers, and GO and REV handle throttle.
auto DecideStickKeys(std::optional<StickPosition> stick, std::optional<Heading> facing, Reverse reverse) -> StickKeys
{
    if (!stick || hypotf(stick->x, stick->y) < kStickDeadzone)
    {
        return {.steer = Steer::None, .forward = false};
    }
    if (!facing)
    {
        const Steer steer = stick->x < -kSteerDeadzone  ? Steer::Left
                            : stick->x > kSteerDeadzone ? Steer::Right
                                                        : Steer::None;
        return {.steer = steer, .forward = false};
    }
    const float rad = atan2f(stick->x, stick->y);
    const Heading target = Heading::Wrap(static_cast<int>(roundf(rad * (kHalfTurn / std::numbers::pi_v<float>))));
    const int diff = WrapSigned(*facing, target);
    const Steer steer = diff > kTurnDeadzone ? Steer::Left : diff < -kTurnDeadzone ? Steer::Right : Steer::None;
    return {.steer = steer, .forward = reverse == Reverse::Released && diff > -kWalkCone && diff < kWalkCone};
}

// Where the local player is, as far as the controls care.
enum class Player : uint8_t
{
    NoGame,
    OnFoot,
    InCar,
};

constexpr auto ControlModeFor(std::optional<FrontendState::FrontendState> frontend, Player player) -> ControlMode
{
    if (frontend == FrontendState::User_Typing_New_Player_Name_3 || frontend == FrontendState::User_Typing_Password_5)
    {
        return ControlMode::TextEntry;
    }
    switch (player)
    {
    case Player::NoGame:
        return ControlMode::Menu;
    case Player::OnFoot:
        return ControlMode::OnFoot;
    case Player::InCar:
        return ControlMode::InCar;
    }
    std::unreachable();
}
static_assert(ControlModeFor(FrontendState::User_Typing_Password_5, Player::InCar) == ControlMode::TextEntry);
static_assert(ControlModeFor(FrontendState::Menu_Navigation_1, Player::NoGame) == ControlMode::Menu);
static_assert(ControlModeFor(std::nullopt, Player::InCar) == ControlMode::InCar);

jclass gControlsClass = nullptr;
jmethodID gOnControlModeChanged = nullptr;
// None until the first report and after ResendControlMode.
std::optional<ControlMode> gLastSentMode;

auto LocalPlayerPed() -> Ped*
{
    if ((gGame_0x40_67E008 == nullptr) || (gGame_0x40_67E008->field_38_local_player == nullptr))
    {
        return nullptr;
    }
    return gGame_0x40_67E008->field_38_local_player->field_2C4_player_ped;
}

auto PlayerNow() -> Player
{
    if (gGame_0x40_67E008 == nullptr)
    {
        return Player::NoGame;
    }
    const Ped* ped = LocalPlayerPed();
    return ((ped != nullptr) && ped->field_16C_car != nullptr) ? Player::InCar : Player::OnFoot;
}

auto FrontendNow() -> std::optional<FrontendState::FrontendState>
{
    if (gFrontend_67DC84 == nullptr)
    {
        return std::nullopt;
    }
    return static_cast<FrontendState::FrontendState>(gFrontend_67DC84->field_110_state);
}

// The player's heading while on foot with a sprite; none in a car or with no player.
auto OnFootFacing() -> std::optional<Heading>
{
    const Ped* ped = LocalPlayerPed();
    if ((ped == nullptr) || ped->field_16C_car != nullptr || (ped->field_168_game_object == nullptr) ||
        (ped->field_168_game_object->field_80_sprite_ptr == nullptr))
    {
        return std::nullopt;
    }
    return Heading::Wrap(static_cast<int>(ped->field_168_game_object->field_80_sprite_ptr->field_0_rotation.rValue));
}

void SetSynthDirs(StickKeys keys)
{
    const std::array<std::pair<Direction, bool>, 3> wanted = {{
        {Direction::Left, keys.steer == Steer::Left},
        {Direction::Right, keys.steer == Steer::Right},
        {Direction::Up, keys.forward},
    }};
    for (const auto& [direction, held] : wanted)
    {
        StateOf(direction).synth = held;
        Sync(direction);
    }
}

auto ReverseNow() -> Reverse
{
    return StateOf(Direction::Down).pressed ? Reverse::Held : Reverse::Released;
}

void UpdateStick()
{
    SetSynthDirs(DecideStickKeys(gStick, OnFootFacing(), ReverseNow()));
}

void ApplyKey(const KeyEvent& event)
{
    if (const std::optional<Direction> direction = DirectionOf(event.dik))
    {
        StateOf(*direction).pressed = event.action == KeyAction::Down;
        Sync(*direction);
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
    gDirections = {};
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
auto ParseKey(jint scancode, jint vk, jboolean down, jint ch) -> KeyEvent
{
    GTA2_ASSERT(scancode > 0 && scancode <= 0xFF, "scan code %d is not a DIK code", scancode);
    GTA2_ASSERT(vk >= 0 && vk <= 0xFF, "virtual key %d is not a VK code", vk);
    GTA2_ASSERT(ch >= 0 && ch <= 0xFFFF, "character %d is not UTF-16", ch);
    return {.dik = Dik{static_cast<uint8_t>(scancode)},
            .vk = Vk{static_cast<uint8_t>(vk)},
            .action = (down != 0u) ? KeyAction::Down : KeyAction::Up,
            .typed = (ch != 0) ? std::optional<char16_t>(static_cast<char16_t>(ch)) : std::nullopt};
}

void SetKey(JNIEnv* /*unused*/, jobject /*unused*/, jint scancode, jint vk, jboolean down, jint ch)
{
    Queue(ParseKey(scancode, vk, down, ch));
}

void SetStick(JNIEnv* /*unused*/, jobject /*unused*/, jfloat dx, jfloat dy, jboolean active)
{
    Queue(StickSample{(active != 0u) ? std::optional<StickPosition>(StickPosition{.x = dx, .y = dy}) : std::nullopt});
}

// Game thread (Kotlin posts it with GameThread.post).
void ReleaseAllKeysNative(JNIEnv* /*unused*/, jobject /*unused*/)
{
    ReleaseAll();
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
    std::array<jfloat, 4 * kMaxControlButtons> kept{};
    env->GetFloatArrayRegion(boxes, 0, floats, kept.data());
    if (env->ExceptionCheck() != 0u)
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
    const ControlMode mode = ControlModeFor(FrontendNow(), PlayerNow());
    if ((gControlsClass == nullptr) || (gOnControlModeChanged == nullptr) || mode == gLastSentMode)
    {
        return;
    }
    gLastSentMode = mode;
    const jint id = static_cast<jint>(mode);
    env->CallStaticVoidMethod(gControlsClass, gOnControlModeChanged, id);
    if (env->ExceptionCheck() != 0u)
    {
        env->ExceptionDescribe();
        GTA2_ASSERT(false, "ControlsNative.onControlModeChanged(%d) threw", id);
    }
}

void ResendControlMode()
{
    gLastSentMode.reset();
}

auto RegisterNatives(JNIEnv* env) -> bool
{
    static const JNINativeMethod kMethods[] = {
        {"setKey", "(IIZI)V", reinterpret_cast<void*>(SetKey)},
        {"releaseAllKeys", "()V", reinterpret_cast<void*>(ReleaseAllKeysNative)},
        {"setStick", "(FFZ)V", reinterpret_cast<void*>(SetStick)},
        {"setControlsLayer", "(Ljava/nio/ByteBuffer;II)V", reinterpret_cast<void*>(SetControlsLayer)},
        {"setControlsPressedLayer", "(Ljava/nio/ByteBuffer;IIII[FII)V",
         reinterpret_cast<void*>(SetControlsPressedLayer)},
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
    gOnControlModeChanged =
        (gControlsClass != nullptr) ? env->GetStaticMethodID(gControlsClass, "onControlModeChanged", "(I)V") : nullptr;
    return gOnControlModeChanged != nullptr;
}
} // namespace PortControls
