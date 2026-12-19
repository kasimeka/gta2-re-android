// Touch and gamepad input: key events, the on-foot analog stick, and the control mode the player is in.
//
// Keys and the stick arrive on the UI thread, which only queues them (gPending); the game's thread applies them at
// the start of each refresh, so all input state below belongs to the game's thread and takes no lock.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <variant>

#include "Frontend.hpp"
#include "common/log.h"
#include "Game.hpp"
#include "KeyboardLayout.hpp"
#include "Ped.hpp"
#include "Player.hpp"
#include "char.hpp"
#include "sprite.hpp"
#include "types.hpp"
#include "common/overloaded.h"
#include "common/port_api.h"
#include "common/spsc_ring.h"
#include "controls/controls.h"
#include "controls/keyboard.h"

namespace
{
using Keyboard::Dik;
using Keyboard::KeyAction;
using Keyboard::KeyEvent;
using Keyboard::Vk;

using PortControls::ControlMode;
using PortControls::StickPosition;

struct StickSample
{
    std::optional<StickPosition> held; // none: the stick was let go
};
// A character from the system keyboard, pressed as the key that types it in the game's keyboard layout.
struct TypedChar
{
    char16_t character;
};
using InputEvent = std::variant<KeyEvent, StickSample, TypedChar>;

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

constexpr auto CodesOf(Direction direction) -> DirectionCodes
{
    return kDirectionCodes[static_cast<size_t>(direction)];
}

constexpr auto DirectionOf(Dik dik) -> std::optional<Direction>
{
    constexpr std::array kAll{Direction::Left, Direction::Right, Direction::Up, Direction::Down};
    const auto* const found =
        std::ranges::find_if(kAll, [dik](Direction direction) { return CodesOf(direction).dik.code == dik.code; });
    return found == kAll.end() ? std::nullopt : std::optional{*found};
}
static_assert(DirectionOf(kDirectionCodes[2].dik) == Direction::Up && !DirectionOf(Dik{0}));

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

auto StateOf(Direction direction) -> DirectionKey&
{
    return gDirections[static_cast<size_t>(direction)];
}

constexpr auto HeldBy(const DirectionKey& k) -> bool
{
    return k.synth || k.pressed;
}

// Sends the key's combined state to the game when it changed.
void Sync(Direction direction)
{
    DirectionKey& k = StateOf(direction);
    if (HeldBy(k) != k.sent)
    {
        k.sent = HeldBy(k);
        const DirectionCodes codes = CodesOf(direction);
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
constexpr auto WrapSigned(Heading from, Heading target) -> int
{
    const int diff = target.Value() - from.Value();
    if (diff > kHalfTurn)
    {
        return diff - kFullTurn;
    }
    return diff < -kHalfTurn ? diff + kFullTurn : diff;
}
// NOLINTNEXTLINE(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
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
constexpr auto SteerToward(float value, float deadzone) -> Steer
{
    if (value < -deadzone)
    {
        return Steer::Left;
    }
    return value > deadzone ? Steer::Right : Steer::None;
}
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
        return {.steer = SteerToward(stick->x, kSteerDeadzone), .forward = false};
    }
    const float rad = atan2f(stick->x, stick->y);
    const Heading target = Heading::Wrap(static_cast<int>(roundf(rad * (kHalfTurn / std::numbers::pi_v<float>))));
    const int diff = WrapSigned(*facing, target);
    return {.steer = SteerToward(static_cast<float>(-diff), static_cast<float>(kTurnDeadzone)),
            .forward = reverse == Reverse::Released && diff > -kWalkCone && diff < kWalkCone};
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

// The character set of a data/keyboard/*_kb.cfg file: Windows-1251 for Russian's, Latin-1 for the others'.
enum class CodePage : uint8_t
{
    Latin1,
    Windows1251,
};

// KeyboardLayout::field_200_keyBoardLayout for rus_kb.cfg (KbLang_Russian in KeyboardLayout.cpp).
constexpr s32 kRussianLayout = 6;

constexpr auto CodePageOf(s32 layout) -> CodePage
{
    return layout == kRussianLayout ? CodePage::Windows1251 : CodePage::Latin1;
}

// The byte a keyboard file holds for [character]; none for a character its code page lacks.
constexpr auto ByteOf(CodePage page, char16_t character) -> std::optional<uint8_t>
{
    constexpr char16_t kAsciiEnd = 0x80;
    constexpr char16_t kLatin1End = 0x100;
    constexpr char16_t kCyrillicA = u'\u0410';
    constexpr char16_t kCyrillicYaSmall = u'\u044F';
    constexpr uint8_t kCp1251A = 0xC0;
    constexpr uint8_t kCp1251Yo = 0xA8;
    constexpr uint8_t kCp1251YoSmall = 0xB8;
    if (character < kAsciiEnd)
    {
        return static_cast<uint8_t>(character);
    }
    switch (page)
    {
    case CodePage::Latin1:
        return character < kLatin1End ? std::optional{static_cast<uint8_t>(character)} : std::nullopt;
    case CodePage::Windows1251:
        if (character >= kCyrillicA && character <= kCyrillicYaSmall)
        {
            return static_cast<uint8_t>(character - kCyrillicA + kCp1251A);
        }
        if (character == u'\u0401') // Ё
        {
            return kCp1251Yo;
        }
        if (character == u'\u0451') // ё
        {
            return kCp1251YoSmall;
        }
        return std::nullopt;
    }
    std::unreachable();
}
// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(ByteOf(CodePage::Windows1251, u'\u042F') == 0xDF && ByteOf(CodePage::Windows1251, u'\u0430') == 0xE0);
static_assert(ByteOf(CodePage::Latin1, u'\u00E9') == 0xE9 && !ByteOf(CodePage::Windows1251, u'\u00E9'));
static_assert(!ByteOf(CodePage::Latin1, u'\u0449') && ByteOf(CodePage::Windows1251, u'Q') == u'Q');
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

// The files list letters as capitals.
constexpr auto CapitalOf(char16_t character) -> char16_t
{
    constexpr char16_t kCaseOffset = 0x20;
    const bool asciiSmall = character >= u'a' && character <= u'z';
    const bool latin1Small = character >= u'\u00E0' && character <= u'\u00FE' && character != u'\u00F7'; // ÷
    const bool cyrillicSmall = character >= u'\u0430' && character <= u'\u044F';
    if (character == u'\u0451') // ё
    {
        return u'\u0401';
    }
    return (asciiSmall || latin1Small || cyrillicSmall) ? static_cast<char16_t>(character - kCaseOffset) : character;
}
static_assert(CapitalOf(u'q') == u'Q' && CapitalOf(u'\u00E9') == u'\u00C9' && CapitalOf(u'\u00F7') == u'\u00F7');
static_assert(CapitalOf(u'\u0447') == u'\u0427' && CapitalOf(u'\u044F') == u'\u042F' && CapitalOf(u'1') == u'1');

constexpr Dik kSpace{0x39};
constexpr size_t kLayoutKeys = 256;

// The key that types [character] with [keys], a layout in [page]; the name entry treats space as its own key.
constexpr auto ScanCodeOf(std::span<const s16, kLayoutKeys> keys, CodePage page, char16_t character)
    -> std::optional<Dik>
{
    if (character == u' ')
    {
        return kSpace;
    }
    for (const char16_t candidate : {character, CapitalOf(character)})
    {
        const std::optional<uint8_t> wanted = ByteOf(page, candidate);
        const auto found = wanted ? std::ranges::find(keys, static_cast<s16>(*wanted)) : keys.end();
        if (found != keys.end())
        {
            return Dik{static_cast<uint8_t>(found - keys.begin())};
        }
    }
    return std::nullopt;
}

void ApplyTyped(TypedChar typed)
{
    // The game's own name entry does the same before each key it reads.
    KeyboardLayout::RecreateIfLayoutChanged_4D5FD0();
    const KeyboardLayout& layout = *gKeybrd_0x204_6F52F4;
    const std::optional<Dik> dik =
        ScanCodeOf(layout.field_0_keys, CodePageOf(layout.field_200_keyBoardLayout), typed.character);
    if (!dik)
    {
        return;
    }
    for (const KeyAction action : {KeyAction::Down, KeyAction::Up})
    {
        Keyboard::Apply({.dik = *dik, .vk = Vk{0}, .action = action, .typed = std::nullopt});
    }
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
    std::visit(Overloaded{
                   [](const KeyEvent& key) { ApplyKey(key); },
                   [](const StickSample& stick) { gStick = stick.held; },
                   [](TypedChar typed) { ApplyTyped(typed); },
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
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the Android log is printf-style
        PortLog::Print(PortLog::Level::Warn, "GTA2_INPUT",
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
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the Android log is printf-style
        PortLog::Print(PortLog::Level::Warn, "GTA2_INPUT",
                       "input queue full (kMaxPendingInputEvents = %zu): dropping input until the game catches up",
                       kMaxPendingInputEvents);
    }
}

} // namespace

namespace PortControls
{
void QueueKey(const KeyEvent& event)
{
    Queue(event);
}

void QueueStick(std::optional<StickPosition> held)
{
    Queue(StickSample{held});
}

void QueueTyped(char16_t character)
{
    Queue(TypedChar{character});
}

void BeforeFrame()
{
    DrainPending();
    UpdateStick();
}

void ReleaseAllKeys()
{
    ReleaseAll();
}

auto CurrentMode() -> ControlMode
{
    return ControlModeFor(FrontendNow(), PlayerNow());
}
} // namespace PortControls
