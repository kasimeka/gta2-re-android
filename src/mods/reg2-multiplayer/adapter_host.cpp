#include "mods/reg2-multiplayer/adapter.h"

#include "mods/reg2-multiplayer/port_globals.h"

#include <windows.h>
#include <types.hpp>
#include "NetPlay.hpp"
#include "rng.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace PortMultiplayer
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
std::atomic<bool> gScoresHeld{false};

constexpr size_t kChatQueueCap = 256;
std::array<uint16_t, kChatQueueCap> gChatQueue{};
std::atomic<size_t> gChatHead{0};
std::atomic<size_t> gChatTail{0};

auto NowNsImpl() -> unsigned long long
{
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<unsigned long long>(ts.tv_sec) * 1000000000ULL + static_cast<unsigned long long>(ts.tv_nsec);
}

// reG2's port/src/cd_scripts.cpp: the CD release's res-2p..res-6p.SCR, each counted as the freeware's
struct CdScript
{
    uint32_t mCdCrc;
    uint32_t mFreewareCrc;
    uint32_t mGenerator; // the first changed generator's offset in the script data; the second is 0x48 after it
};
constexpr std::array<CdScript, 5> kCdScripts{{
    {0x08EA64EB, 0x93AB6BC9, 0x2AD4},
    {0xEEC14D32, 0xBDADCD12, 0x2AF0},
    {0x5250B2E2, 0x221DB4C4, 0x2B0C},
    {0x1C8D0F49, 0xB69AC4CB, 0x2B28},
    {0x5C8D77BB, 0x88F9DFB3, 0x2B44},
}};

// reG2's CdScripts::Fix: a data file's CRC-32 (zlib's, as the server's), 0 when it is missing; a CD script's is the
// freeware's, and its script data (when given) gets the freeware's two generators
auto FixCdScript(const char* path, uint8_t* scriptData) -> uint32_t
{
    FILE* f = gta2_fopen(path, "rb");
    if (f == nullptr)
    {
        return 0;
    }
    uLong crc = crc32(0L, Z_NULL, 0);
    std::array<Bytef, 1 << 16> buffer{};
    size_t n = 0;
    while ((n = fread(buffer.data(), 1, buffer.size(), f)) > 0)
    {
        crc = crc32(crc, buffer.data(), static_cast<uInt>(n));
    }
    gta2_fclose(f);

    const auto script = std::ranges::find(kCdScripts, static_cast<uint32_t>(crc), &CdScript::mCdCrc);
    if (script == kCdScripts.end())
    {
        return static_cast<uint32_t>(crc);
    }
    if (scriptData != nullptr)
    {
        // SCR_GENERATOR's mType, mObjId and mAmmo: the CD's two 5-shot rocket launchers become powerups 237 and 235
        uint8_t* first = scriptData + script->mGenerator;
        uint8_t* second = first + 0x48;
        first[2] = 32; // GENERATOR_DECSET4
        first[0x1A] = 237;
        first[0x20] = 0;
        second[0x1A] = 235;
        second[0x20] = 1;
    }
    return script->mFreewareCrc;
}

auto PopChatChar() -> uint16_t
{
    const size_t head = gChatHead.load(std::memory_order_relaxed);
    const size_t tail = gChatTail.load(std::memory_order_acquire);
    if (head == tail)
    {
        return 0;
    }
    const uint16_t ch = gChatQueue[head % kChatQueueCap];
    gChatHead.store(head + 1, std::memory_order_release);
    return ch;
}

const reg2client::Host kHost = {
    .Globals = []() -> std::span<const reg2client::PortGlobal* const> {
        size_t count = 0;
        const PortGlobalEntry* const* ptr = RegisteredGlobals(&count);
        return {reinterpret_cast<const reg2client::PortGlobal* const*>(ptr), count};
    },
    .GlobalAt = [](unsigned int ogAddr) -> void* { return RegisteredGlobalAtOrDie(ogAddr); },
    .PointeeSizeOfNetPlay = [](reg2client::NetPlayPtr) -> unsigned int {
        return static_cast<unsigned int>(sizeof(NetPlay));
    },
    .interp =
        {
            .SetOffset = [](reg2client::SpritePtr, reg2client::f32, reg2client::f32, reg2client::s32,
                            reg2client::f32) {},
            .OffsetOf = [](reg2client::SpritePtr, reg2client::f32*, reg2client::f32*, reg2client::s32*) -> bool {
                return false;
            },
            .GlideFrom = [](reg2client::SpritePtr, reg2client::f32, reg2client::f32, reg2client::f64) {},
            .GlideOffset = [](reg2client::SpritePtr, reg2client::f32*, reg2client::f32*) -> bool { return false; },
            .SlideFrom = [](reg2client::SpritePtr, reg2client::SpritePtr, reg2client::f32, bool) {},
            .SnapshotResim = []() {},
            .TakeSlideMeasure = [](reg2client::f32*, reg2client::f32*) -> bool { return false; },
        },
    .shotFlash =
        {
            .Add = [](reg2client::SpritePtr, reg2client::u32) {},
            .Clear = []() {},
            .SetTick = [](reg2client::u32) {},
        },
    .menu =
        {
            .PauseOpen = []() -> bool { return false; },
            .PauseHandleKey = [](reg2client::s32, reg2client::u16) -> bool { return false; },
            .PauseTakeChoice = []() -> reg2client::s32 { return 0; },
            .OfferNetwork = [](reg2client::s32, const wchar_t*) {},
            .OnPlayers = []() -> bool { return false; },
        },
    .OpenFile = gta2_fopen,
    .FixCdScript = FixCdScript,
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
            .ScoresHeld = []() -> bool { return gScoresHeld.load(std::memory_order_relaxed); },
            .TypedChar = [](int /*dik*/) -> unsigned short { return PopChatChar(); },
        },
    .GameRandInt = [](reg2client::s16 max) -> reg2client::s16 { return gRng_6F6784.get_int_4F7AE0(max); },
    .TrafficLimit = []() -> reg2client::s32 { return 16; },
    .UiCentred = [](bool /*on*/) {},
};

} // namespace

auto BuildReg2Host() -> const reg2client::Host&
{
    return kHost;
}

auto InitReg2Client() -> reg2client::Hooks&
{
    static reg2client::Hooks& hooks = reg2client::Init(BuildReg2Game(), BuildReg2Host());
    return hooks;
}

void NotifyFrameRendered()
{
    gFrameCount.fetch_add(1, std::memory_order_relaxed);
}

void SetScoresHeld(bool held)
{
    gScoresHeld.store(held, std::memory_order_relaxed);
}

void PushChatChar(uint16_t ch)
{
    const size_t tail = gChatTail.load(std::memory_order_relaxed);
    const size_t head = gChatHead.load(std::memory_order_acquire);
    if (tail - head >= kChatQueueCap)
    {
        return;
    }
    gChatQueue[tail % kChatQueueCap] = ch;
    gChatTail.store(tail + 1, std::memory_order_release);
}

} // namespace PortMultiplayer
