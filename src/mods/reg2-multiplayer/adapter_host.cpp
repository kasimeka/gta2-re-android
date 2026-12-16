#include "mods/reg2-multiplayer/adapter.h"

#include "mods/reg2-multiplayer/port_globals.h"
#include "mods/reg2-multiplayer/quit_prompt.h"
#include "mods/reg2-multiplayer/smoothing.h"

#include <reg2client/decomp.hpp>
#include <reg2client/game_generated.hpp>
#include <reg2client/hooks.hpp>
#include <reg2client/host.hpp>
#include <reg2client/port_stats.hpp>
#include <reg2client/reg2client.hpp>

#include <windows.h>
#include "NetPlay.hpp"
#include "rng.hpp"

#include <zconf.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <utility>

namespace PortReg2Multiplayer
{
namespace
{

static_assert(sizeof(PortGlobalEntry) == sizeof(reg2client::PortGlobal), "PortGlobal layout must match reg2client");
static_assert(offsetof(PortGlobalEntry, mVar) == offsetof(reg2client::PortGlobal, mVar));
static_assert(offsetof(PortGlobalEntry, mSize) == offsetof(reg2client::PortGlobal, mSize));
static_assert(offsetof(PortGlobalEntry, mPointeeSize) == offsetof(reg2client::PortGlobal, mPointeeSize));
static_assert(offsetof(PortGlobalEntry, mName) == offsetof(reg2client::PortGlobal, mName));
static_assert(offsetof(PortGlobalEntry, mOgAddr) == offsetof(reg2client::PortGlobal, mOgAddr));

std::atomic<unsigned> gFrameCount{0};

// The character each key's last press typed (reG2's port_TypedChar), by DirectInput code: the UI thread notes it as
// it presses the key, the netcode reads it on the game thread for the server's copy of the chat
constexpr size_t kDiks = 256;
std::array<std::atomic<uint16_t>, kDiks> gTyped{};

auto NowNsImpl() -> unsigned long long
{
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<unsigned long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

// reG2's port/src/cd_scripts.cpp: the CD release's res-2p..res-6p.SCR, each counted as the freeware's
struct CdScript
{
    uint32_t mCdCrc;
    uint32_t mFreewareCrc;
    uint32_t mGenerator; // the first changed generator's offset in the script data; the second is 0x48 after it
};
constexpr std::array<CdScript, 5> kCdScripts{{
    {.mCdCrc = 0x08EA64EB, .mFreewareCrc = 0x93AB6BC9, .mGenerator = 0x2AD4},
    {.mCdCrc = 0xEEC14D32, .mFreewareCrc = 0xBDADCD12, .mGenerator = 0x2AF0},
    {.mCdCrc = 0x5250B2E2, .mFreewareCrc = 0x221DB4C4, .mGenerator = 0x2B0C},
    {.mCdCrc = 0x1C8D0F49, .mFreewareCrc = 0xB69AC4CB, .mGenerator = 0x2B28},
    {.mCdCrc = 0x5C8D77BB, .mFreewareCrc = 0x88F9DFB3, .mGenerator = 0x2B44},
}};

// reG2's CdScripts::Fix: a data file's CRC-32 (zlib's, as the server's), 0 when it is missing; a CD script's is the
// freeware's, and its script data (when given) gets the freeware's two generators
auto FixCdScript(const char* path, uint8_t* scriptData) -> uint32_t
{
    FILE* file = gta2_fopen(path, "rb");
    if (file == nullptr)
    {
        return 0;
    }
    constexpr size_t kChunk = size_t{1} << 16U;
    uLong crc = crc32(0L, Z_NULL, 0);
    std::array<Bytef, kChunk> buffer{};
    size_t n = 0;
    while ((n = fread(buffer.data(), 1, buffer.size(), file)) > 0)
    {
        crc = crc32(crc, buffer.data(), static_cast<uInt>(n));
    }
    gta2_fclose(file);

    const auto* const script = std::ranges::find(kCdScripts, static_cast<uint32_t>(crc), &CdScript::mCdCrc);
    if (script == kCdScripts.end())
    {
        return static_cast<uint32_t>(crc);
    }
    if (scriptData != nullptr)
    {
        // SCR_GENERATOR's mType, mObjId and mAmmo: the CD's two 5-shot rocket launchers become powerups 237 and 235
        constexpr size_t kSecondGenerator = 0x48;
        constexpr size_t kType = 2;
        constexpr size_t kObjId = 0x1A;
        constexpr size_t kAmmo = 0x20;
        constexpr uint8_t kDecSet4 = 32; // GENERATOR_DECSET4
        constexpr uint8_t kFirstPowerup = 237;
        constexpr uint8_t kSecondPowerup = 235;
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic): the netcode hands the script data over bare
        uint8_t* first = scriptData + script->mGenerator;
        uint8_t* second = first + kSecondGenerator;
        first[kType] = kDecSet4;
        first[kObjId] = kFirstPowerup;
        first[kAmmo] = 0;
        second[kObjId] = kSecondPowerup;
        second[kAmmo] = 1;
        // NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
    return script->mFreewareCrc;
}

auto TypedBy(int dik) -> uint16_t
{
    return dik >= 0 && std::cmp_less(dik, kDiks) ? gTyped.at(static_cast<size_t>(dik)).load(std::memory_order_acquire)
                                                 : 0;
}

// What the netcode asks for as its traffic limit (Host::TrafficLimit)
constexpr reg2client::s32 kTrafficLimit = 16;

// NOLINTBEGIN(bugprone-easily-swappable-parameters,cppcoreguidelines-interfaces-global-init): reg2client's signatures;
// the lambdas read the game's globals when called, not here
const reg2client::Host kHost = {
    .Globals = []() -> std::span<const reg2client::PortGlobal* const> {
        size_t count = 0;
        const PortGlobalEntry* const* ptr = RegisteredGlobals(&count);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the library's mirror of PortGlobalEntry
        return {reinterpret_cast<const reg2client::PortGlobal* const*>(ptr), count};
    },
    .GlobalAt = [](unsigned int ogAddr) -> void* { return RegisteredGlobalAtOrDie(ogAddr); },
    .PointeeSizeOfNetPlay = [](reg2client::NetPlayPtr) -> unsigned int {
        return static_cast<unsigned int>(sizeof(NetPlay));
    },
    .interp =
        {
            .SetOffset =
                [](reg2client::SpritePtr sprite, reg2client::f32 dx, reg2client::f32 dy, reg2client::s32 rot,
                   reg2client::f32 ease) { Smoothing::SetOffset(static_cast<Sprite*>(sprite), dx, dy, rot, ease); },
            .OffsetOf = [](reg2client::SpritePtr sprite, reg2client::f32* dx, reg2client::f32* dy, reg2client::s32* rot)
                -> bool { return Smoothing::OffsetOf(static_cast<Sprite*>(sprite), dx, dy, rot); },
            .GlideFrom =
                [](reg2client::SpritePtr sprite, reg2client::f32 dx, reg2client::f32 dy, reg2client::f64 steps) {
                    Smoothing::GlideFrom(static_cast<Sprite*>(sprite), dx, dy, steps);
                },
            .GlideOffset = [](reg2client::SpritePtr sprite, reg2client::f32* dx, reg2client::f32* dy) -> bool {
                return Smoothing::GlideOffset(static_cast<Sprite*>(sprite), dx, dy);
            },
            .SlideFrom =
                [](reg2client::SpritePtr sprite, reg2client::SpritePtr from, reg2client::f32 muzzle, bool slide) {
                    Smoothing::SlideFrom(static_cast<Sprite*>(sprite), static_cast<Sprite*>(from), muzzle, slide);
                },
            .SnapshotResim = Smoothing::SnapshotResim,
            .TakeSlideMeasure = Smoothing::TakeSlideMeasure,
        },
    .shotFlash =
        {
            .Add = [](reg2client::SpritePtr, reg2client::u32) {},
            .Clear = []() {},
            .SetTick = [](reg2client::u32) {},
        },
    .menu =
        {
            .PauseOpen = QuitPrompt::IsOpen,
            .PauseHandleKey = QuitPrompt::HandleKey,
            .PauseTakeChoice = QuitPrompt::TakeChoice,
            .OfferNetwork = [](reg2client::s32, const wchar_t*) {},
            .OnPlayers = []() -> bool { return false; },
        },
    .OpenFile = gta2_fopen,
    .FixCdScript = FixCdScript,
    // Every map is played, whatever its files: the server's own Industrial-6P too
    .DifferingMapFile = nullptr,
    .FontRemap = [](reg2client::s32 /*font*/, reg2client::s32 player) -> reg2client::s32 { return player; },
    .MixerStats =
        [](reg2client::PortMixerStats* out) {
            if (out != nullptr)
            {
                std::memset(out, 0, sizeof(*out));
            }
        },
    .clock =
        {
            .NowMs = []() -> uint32_t { return static_cast<uint32_t>(timeGetTime()); },
            .NowNs = NowNsImpl,
            .Speed = []() -> double { return 1.0; },
            .FrameCount = []() -> unsigned { return gFrameCount.load(std::memory_order_relaxed); },
        },
    .input =
        {
            .PadMode = []() -> bool { return false; },
            // Always: the touch controls are this port's only ones
            .TouchMode = []() -> bool { return true; },
            // The MP button opens this mod's own menu (menu.cpp), not the netcode's scoreboard
            .ScoresHeld = []() -> bool { return false; },
            .TypedChar = [](int dik) -> unsigned short { return TypedBy(dik); },
        },
    .GameRandInt = [](reg2client::s16 max) -> reg2client::s16 { return gRng_6F6784.get_int_4F7AE0(max); },
    .TrafficLimit = []() -> reg2client::s32 { return kTrafficLimit; },
    .UiCentred = [](bool /*on*/) {},
};
// NOLINTEND(bugprone-easily-swappable-parameters,cppcoreguidelines-interfaces-global-init)

} // namespace

auto BuildReg2Host() -> const reg2client::Host&
{
    return kHost;
}

auto InitReg2Client() -> reg2client::Hooks&
{
    static reg2client::Hooks& hooks = (RouteStdoutToLog(), reg2client::Init(BuildReg2Game(), BuildReg2Host()));
    return hooks;
}

void NotifyFrameRendered()
{
    gFrameCount.fetch_add(1, std::memory_order_relaxed);
}

void NoteTyped(uint8_t dik, uint16_t typed)
{
    gTyped.at(dik).store(typed, std::memory_order_release);
}

} // namespace PortReg2Multiplayer
