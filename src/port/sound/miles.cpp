// Miles Sound System calls used by the game (55 of them), over the port's AAudio
// mixer (sound/audio.cpp).
//
// Effects: the game points samples at PCM inside its loaded sound bank; each
// handle owns a mixer voice, which plays that PCM in place.
// Status ("is it still playing?") is answered here from the sample's real
// duration on the wall clock, so game logic keeps the original pacing even
// while the mixer is paused.
// Streams (speech, radio, music) are PCM or IMA ADPCM WAV files decoded a chunk
// at a time as they play on a stream voice; their status and position come from the mixer.
#include "3rdParty/mss.h"
#include "common/gta2_assert.h"
#ifdef GTA2_DEBUG_CHECKS
#include "common/log.h"
#endif
#include "common/normalise_path.h"
#include "common/overloaded.h"
#include "common/port_api.h"
#include "sound/audio.h"
#include "sound/sound.h"
#include <cstdlib>
#include <cstring>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <mmsystem.h>
#include <optional>
#include <ratio>
#include <utility>
#include <variant>
#include <windows.h>

namespace
{
// Pool slots: a handle's id is its slot index.
enum class SampleId : size_t
{
};
enum class StreamId : size_t
{
};

// Fixed handle pool. The game holds a handle as its slot index + 1 cast to the handle type, so no handle is null;
// it is valid from Acquire to Release, and At checks both.
template <typename Id, typename T, size_t N>
class HandlePool
{
  public:
    auto Acquire(const T& value) -> Id
    {
        const auto free = std::ranges::find_if(mSlots, [](const std::optional<T>& slot) { return !slot.has_value(); });
        GTA2_ASSERT(free != mSlots.end(), "all %zu handles of a pool taken", N);
        free->emplace(value);
        return Id{static_cast<size_t>(free - mSlots.begin())};
    }

    void Release(Id slotId)
    {
        At(slotId);
        mSlots[std::to_underlying(slotId)].reset();
    }

    auto At(Id slotId) -> T&
    {
        const size_t slot = std::to_underlying(slotId);
        GTA2_ASSERT(slot < N && mSlots[slot].has_value(), "handle %zu is not a live slot of a %zu-slot pool", slot + 1,
                    N);
        return *mSlots[slot]; // NOLINT(bugprone-unchecked-optional-access): asserted above
    }

    template <typename F>
    void ForEachLive(const F& action)
    {
        for (size_t slot = 0; slot < N; ++slot)
        {
            if (mSlots[slot])
            {
                action(Id{slot});
            }
        }
    }

    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr): Miles handles are pointers
    template <typename Handle>
    static auto IdOf(Handle handle) -> Id
    {
        return Id{reinterpret_cast<uintptr_t>(handle) - 1}; // null wraps past N: At rejects it
    }

    template <typename Handle>
    static auto HandleOf(Id slotId) -> Handle
    {
        return reinterpret_cast<Handle>(uintptr_t{std::to_underlying(slotId)} + 1);
    }
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr)

  private:
    std::array<std::optional<T>, N> mSlots;
};

using PortAudio::Bits;
using PortAudio::Bytes;
using PortAudio::Forever;
using PortAudio::Frames;
using PortAudio::Layout;
using PortAudio::LoopCount;
using PortAudio::Times;
using PortAudio::Volume;

// A reading of gta2_port_now_ms(), or the time between two.
using ClockMs = std::chrono::duration<double, std::milli>;

struct SampleFormat
{
    Bits bits;
    Layout layout;
};

// Miles' DIG_F_ format flags.
constexpr auto FormatOf(S32 format) -> SampleFormat
{
    return {.bits = ((format & DIG_F_16BITS_MASK) != 0) ? Bits::Sixteen : Bits::Eight,
            .layout = ((format & DIG_F_STEREO_MASK) != 0) ? Layout::Stereo : Layout::Mono};
}

// Miles' U32 is 32 bits on Win32 but unsigned long here; a length past that never came from the game's 32-bit data.
auto BytesOf(U32 len) -> Bytes
{
    GTA2_ASSERT(len <= UINT32_MAX, "Miles sample length %lu past 32 bits", len);
    return Bytes{static_cast<uint32_t>(len)};
}

// A Miles rate, nullopt when not positive: the sample does not play.
auto RateHz(S32 rate) -> std::optional<uint32_t>
{
    return rate > 0 ? std::optional<uint32_t>{static_cast<uint32_t>(rate)} : std::nullopt;
}

// Miles loop count: 0 loops until ended.
auto LoopCountOf(S32 loops) -> LoopCount
{
    return loops == 0 ? LoopCount{Forever{}} : LoopCount{Times{static_cast<uint32_t>(std::max<S32>(loops, 1))}};
}

// Started at `start` on the wall clock and not stopped since.
struct Playing
{
    ClockMs start;
};

// Miles' rate for a sample or stream the game has not set one on.
constexpr uint32_t kDefaultRateHz = 22050;

struct Sample
{
    const void* data = nullptr;
    Bytes len{0};
    std::optional<uint32_t> rateHz = kDefaultRateHz;
    SampleFormat format = FormatOf(DIG_F_MONO_16);
    LoopCount loops = Times{1};
    // Miles' loop block, in bytes of the PCM; no end loops to the PCM's end.
    Bytes loopStart{0};
    std::optional<Bytes> loopEnd = std::nullopt;
    Volume volume = Volume::Full();
    PortAudio::Pan pan = PortAudio::Pan::Centre();
    // nullopt: never started, or stopped. Miles reports both as done, so they are one state.
    std::optional<Playing> playing = std::nullopt;
    // 3D samples: placed around the listener by the placer (sound3d slice). Miles axes: x right, z ahead.
    std::optional<PortAudio::Source3d> placement = std::nullopt;
};

struct Stream
{
    LoopCount loops = Times{1};
    std::optional<uint32_t> rateHz = kDefaultRateHz;
    Volume volume = Volume::Full();
};

// A sample handle plays on the mixer voice of its slot; a stream handle on the stream voice of its slot.
constexpr size_t kMaxSamples = PortAudio::kMaxSampleVoices;
constexpr size_t kMaxStreams = PortAudio::kMaxStreamVoices;
using SamplePool = HandlePool<SampleId, Sample, kMaxSamples>;
using StreamPool = HandlePool<StreamId, Stream, kMaxStreams>;
SamplePool gSamples;
StreamPool gStreams;

// Through the pool's check: a dead handle has no voice.
auto VoiceOf(SampleId sampleId) -> PortAudio::SampleVoice
{
    gSamples.At(sampleId);
    return PortAudio::SampleVoice{static_cast<uint8_t>(std::to_underlying(sampleId))};
}

auto VoiceOf(StreamId streamId) -> PortAudio::StreamVoice
{
    gStreams.At(streamId);
    return PortAudio::StreamVoice{static_cast<uint8_t>(std::to_underlying(streamId))};
}

auto IdOf(HSAMPLE h) -> SampleId
{
    return SamplePool::IdOf(h);
}

auto IdOf(H3DSAMPLE h) -> SampleId
{
    return SamplePool::IdOf(h);
}

auto IdOf(HSTREAM h) -> StreamId
{
    return StreamPool::IdOf(h);
}

auto BytesPerFrame(SampleFormat format) -> uint32_t
{
    return PortAudio::BytesPerFrame(format.bits, format.layout);
}

constexpr double kMsPerSecond = 1000.0;

// How long `len` bytes of PCM play for, every pass; nullopt when it loops until stopped. No rate: it never plays.
auto DurationOf(Bytes len, SampleFormat format, std::optional<uint32_t> rateHz, LoopCount loops)
    -> std::optional<ClockMs>
{
    return std::visit(Overloaded{
                          [](Forever) -> std::optional<ClockMs> { return std::nullopt; },
                          [&](Times times) -> std::optional<ClockMs> {
                              const Frames length = PortAudio::FramesIn(len, BytesPerFrame(format));
                              return rateHz ? ClockMs{kMsPerSecond * length.n / *rateHz * times.N()} : ClockMs{0.0};
                          },
                      },
                      loops);
}

auto SampleStatus(const Sample& sample, ClockMs now) -> U32
{
    if (!sample.playing)
    {
        return SMP_DONE;
    }
    const std::optional<ClockMs> duration = DurationOf(sample.len, sample.format, sample.rateHz, sample.loops);
    return !duration || now - sample.playing->start < *duration ? SMP_PLAYING : SMP_DONE;
}

auto Now() -> ClockMs
{
    return ClockMs{gta2_port_now_ms()};
}

auto StatusNow(SampleId sampleId) -> U32
{
    return SampleStatus(gSamples.At(sampleId), Now());
}

auto MixOf(const Sample& sample) -> PortAudio::Mix
{
    if (sample.placement)
    {
        // A 3D sample exists only once the game opened the 3D provider, offered only when Placement3d is Available.
        return PortAudio::Placement3d::Place(*sample.placement, sample.volume, PortAudio::CurrentOutputLayout());
    }
    return PortAudio::Panned(sample.volume, sample.pan);
}

// Set only on 3D samples' handles.
auto PlacementOf(Sample& sample) -> PortAudio::Source3d&
{
    GTA2_ASSERT(sample.placement.has_value(), "3D placement set on a 2D sample");
    return *sample.placement;
}

auto PcmOf(const Sample& sample) -> PortAudio::PcmView
{
    return {.bytes = {static_cast<const uint8_t*>(sample.data), (sample.data != nullptr) ? sample.len.n : 0},
            .bits = sample.format.bits,
            .layout = sample.format.layout};
}

// Miles' loop block in frames of a PCM `length` long (nullopt when empty). Offsets out of range fall back to Miles'
// defaults: the start to 0, the end (none, 0 or past the PCM) to the PCM's end.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): Miles' loop block, start then end as the game passes them
constexpr auto LoopOf(Frames length, Frames start, std::optional<Frames> end) -> std::optional<PortAudio::Loop>
{
    const Frames endFrame = end && *end > Frames{0} && *end <= length ? *end : length;
    const Frames startFrame = start < endFrame ? start : Frames{0};
    return endFrame > Frames{0} ? std::optional{PortAudio::Loop{.start = startFrame, .end = endFrame}} : std::nullopt;
}
// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(LoopOf(Frames{100}, Frames{10}, std::nullopt)->end == Frames{100});
static_assert(LoopOf(Frames{100}, Frames{10}, Frames{200})->end == Frames{100});
static_assert(LoopOf(Frames{100}, Frames{60}, Frames{50})->start == Frames{0});
static_assert(!LoopOf(Frames{0}, Frames{0}, std::nullopt));
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

#ifdef GTA2_DEBUG_CHECKS
// Each sample the game starts, in the phone's test builds: which sound, how loud, where, and how many play with it.
void LogStart(SampleId sampleId, const Sample& sample)
{
    size_t playing = 0;
    gSamples.ForEachLive([&playing](SampleId id) { playing += gSamples.At(id).playing ? 1 : 0; });
    const bool looped = std::holds_alternative<Forever>(sample.loops);
    if (sample.placement)
    {
        const PortAudio::Source3d& at = *sample.placement;
        PortLog::Print(PortLog::Level::Info, "GTA2_SOUND",
                       "start 3d slot=%zu len=%u rate=%u loop=%d vol=%.2f right=%.1f ahead=%.1f min=%.1f max=%.1f "
                       "playing=%zu",
                       static_cast<size_t>(std::to_underlying(sampleId)), sample.len.n, sample.rateHz.value_or(0),
                       looped ? 1 : 0, sample.volume.Gain(), at.right, at.ahead, at.minDist, at.maxDist, playing);
        return;
    }
    PortLog::Print(PortLog::Level::Info, "GTA2_SOUND", "start 2d slot=%zu len=%u rate=%u loop=%d vol=%.2f playing=%zu",
                   static_cast<size_t>(std::to_underlying(sampleId)), sample.len.n, sample.rateHz.value_or(0),
                   looped ? 1 : 0, sample.volume.Gain(), playing);
}
#endif

void Start(SampleId sampleId)
{
    Sample& sample = gSamples.At(sampleId);
    sample.playing = Playing{Now()};
#ifdef GTA2_DEBUG_CHECKS
    LogStart(sampleId, sample);
#endif
    const PortAudio::PcmView pcm = PcmOf(sample);
    const uint32_t bytesPerFrame = BytesPerFrame(sample.format);
    const auto frames = [bytesPerFrame](Bytes bytes) { return PortAudio::FramesIn(bytes, bytesPerFrame); };
    const std::optional<PortAudio::Loop> loop =
        LoopOf(pcm.Length(), frames(sample.loopStart), sample.loopEnd.transform(frames));
    if (!sample.rateHz || !loop)
    {
        return;
    }
    PortAudio::StartSample(VoiceOf(sampleId),
                           {.pcm = pcm, .rateHz = *sample.rateHz, .plays = sample.loops, .loop = *loop}, MixOf(sample));
}

void Stop(SampleId sampleId)
{
    Sample& sample = gSamples.At(sampleId);
#ifdef GTA2_DEBUG_CHECKS
    PortLog::Print(PortLog::Level::Info, "GTA2_SOUND", "stop slot=%zu len=%u status=%s",
                   static_cast<size_t>(std::to_underlying(sampleId)), sample.len.n,
                   SampleStatus(sample, Now()) == SMP_PLAYING ? "playing" : "done");
#endif
    if (sample.playing)
    {
        PortAudio::StopSample(VoiceOf(sampleId));
    }
    sample.playing.reset();
}

// Per channel per frame: one command, no clock. A voice that already ran out ignores it.
void Update(SampleId sampleId)
{
    const Sample& sample = gSamples.At(sampleId);
    if (sample.playing)
    {
        PortAudio::TuneSample(VoiceOf(sampleId), sample.rateHz, MixOf(sample));
    }
}

void Release(SampleId sampleId)
{
#ifdef GTA2_DEBUG_CHECKS
    PortLog::Print(PortLog::Level::Info, "GTA2_SOUND", "release slot=%zu",
                   static_cast<size_t>(std::to_underlying(sampleId)));
#endif
    PortAudio::StopSample(VoiceOf(sampleId));
    gSamples.Release(sampleId);
}

// Miles byte offsets; an end of -1 is the PCM's end.
void SetLoopBlock(Sample& sample, S32 start, S32 end)
{
    sample.loopStart = Bytes{static_cast<uint32_t>(std::max<S32>(start, 0))};
    sample.loopEnd = end < 0 ? std::nullopt : std::optional{Bytes{static_cast<uint32_t>(end)}};
}

void Tune(StreamId streamId)
{
    const Stream& stream = gStreams.At(streamId);
    PortAudio::TuneStream(VoiceOf(streamId), stream.rateHz, stream.volume);
}

int gDriver;
} // namespace

void PortSound::BeforeBankReload()
{
    gSamples.ForEachLive(Stop);
    PortAudio::Sync();
}

extern "C" {
// NOLINTBEGIN(bugprone-easily-swappable-parameters,readability-non-const-parameter): Miles' signatures

auto AILCALL AIL_startup(void) -> S32
{
    return 1;
}
void AILCALL AIL_shutdown(void)
{
}
auto AILCALL AIL_set_preference(U32, S32 value) -> S32
{
    return value;
}
void AILCALL AIL_delay(S32)
{
}
auto AILCALL AIL_mem_alloc_lock(U32 size) -> void FAR*
{
    return malloc(size); // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): Miles' allocator
}
void AILCALL AIL_mem_free_lock(void FAR* block)
{
    PortAudio::Sync(); // the sound bank: no voice reads it any more
    free(block);       // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): Miles' allocator
}
auto AILCALL AIL_waveOutOpen(HDIGDRIVER FAR* drvr, LPHWAVEOUT FAR* /*unused*/, S32, LPWAVEFORMAT /*unused*/) -> S32
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): opaque to the game
    *drvr = reinterpret_cast<HDIGDRIVER>(&gDriver);
    PortAudio::SetMasterVolume(Volume::Full());
    PortAudio::Resume();
    return 0;
}
void AILCALL AIL_waveOutClose(HDIGDRIVER /*unused*/)
{
}
auto AILCALL AIL_digital_handle_release(HDIGDRIVER /*unused*/) -> S32
{
    return 1;
}
auto AILCALL AIL_digital_handle_reacquire(HDIGDRIVER /*unused*/) -> S32
{
    return 1;
}
void AILCALL AIL_set_digital_master_volume(HDIGDRIVER /*unused*/, S32 volume)
{
    PortAudio::SetMasterVolume(Volume::Of(volume));
}

// 2D samples
auto AILCALL AIL_allocate_sample_handle(HDIGDRIVER /*unused*/) -> HSAMPLE
{
    return SamplePool::HandleOf<HSAMPLE>(gSamples.Acquire(Sample{}));
}
void AILCALL AIL_release_sample_handle(HSAMPLE handle)
{
    if (handle == nullptr)
    {
        return;
    }
    Release(IdOf(handle));
}
void AILCALL AIL_init_sample(HSAMPLE handle)
{
    if (handle == nullptr)
    {
        return;
    }
    Stop(IdOf(handle));
    gSamples.At(IdOf(handle)) = Sample{};
}
// cppcheck-suppress constParameterPointer ; the Miles interface fixes the signature
void AILCALL AIL_set_sample_address(HSAMPLE handle, void FAR* start, U32 len)
{
    Sample& sample = gSamples.At(IdOf(handle));
    sample.data = start;
    sample.len = BytesOf(len);
    sample.loopStart = Bytes{0};
    sample.loopEnd.reset();
}
void AILCALL AIL_set_sample_type(HSAMPLE handle, S32 format, U32)
{
    gSamples.At(IdOf(handle)).format = FormatOf(format);
}
void AILCALL AIL_set_sample_playback_rate(HSAMPLE handle, S32 rate)
{
    gSamples.At(IdOf(handle)).rateHz = RateHz(rate);
    Update(IdOf(handle));
}
void AILCALL AIL_set_sample_volume(HSAMPLE handle, S32 volume)
{
    gSamples.At(IdOf(handle)).volume = Volume::Of(volume);
    Update(IdOf(handle));
}
void AILCALL AIL_set_sample_pan(HSAMPLE handle, S32 pan)
{
    gSamples.At(IdOf(handle)).pan = PortAudio::Pan::Of(pan);
    Update(IdOf(handle));
}
void AILCALL AIL_set_sample_loop_count(HSAMPLE handle, S32 count)
{
    gSamples.At(IdOf(handle)).loops = LoopCountOf(count);
}
void AILCALL AIL_set_sample_loop_block(HSAMPLE handle, S32 start, S32 end)
{
    SetLoopBlock(gSamples.At(IdOf(handle)), start, end);
}
void AILCALL AIL_start_sample(HSAMPLE handle)
{
    Start(IdOf(handle));
}
void AILCALL AIL_end_sample(HSAMPLE handle)
{
    Stop(IdOf(handle));
}
auto AILCALL AIL_sample_status(HSAMPLE handle) -> U32
{
    return StatusNow(IdOf(handle));
}

// 3D samples. With a 3D placement (the sound3d slice compiled in), one provider is offered under the name the game
// looks for (cSampleManager::Init3DProvider); without one, none, and the game keeps its 2D sound.
auto AILCALL AIL_enumerate_3D_providers(HPROENUM FAR* next, HPROVIDER FAR* dest, C8 FAR* FAR* name) -> S32
{
    static auto kName = std::to_array("Microsoft DirectSound3D hardware support");
    if (*next != 0 || !PortAudio::Placement3d::Available())
    {
        return 0;
    }
    *next = 1;
    *dest = 1;
    *name = kName.data();
    return 1;
}
auto AILCALL AIL_open_3D_provider(HPROVIDER /*unused*/) -> M3DRESULT
{
    return PortAudio::Placement3d::Available() ? M3D_NOERR : 1;
}
void AILCALL AIL_close_3D_provider(HPROVIDER /*unused*/)
{
}
// cppcheck-suppress constParameterPointer ; the Miles interface fixes the signature
void AILCALL AIL_3D_provider_attribute(HPROVIDER /*unused*/, C8 FAR* name, void FAR* value)
{
    // The game reads this into one byte (Init3DProvider's u8 count), so only one is written.
    if ((value != nullptr) && strcmp(name, "Maximum supported samples") == 0)
    {
        *static_cast<U8*>(value) = static_cast<U8>(PortAudio::kGame3dChannels);
    }
}
void AILCALL AIL_set_3D_provider_preference(HPROVIDER /*unused*/, C8 FAR*, void FAR* /*unused*/)
{
}
auto AILCALL AIL_allocate_3D_sample_handle(HPROVIDER /*unused*/) -> H3DSAMPLE
{
    return SamplePool::HandleOf<H3DSAMPLE>(gSamples.Acquire(Sample{.placement = PortAudio::Source3d{}}));
}
void AILCALL AIL_release_3D_sample_handle(H3DSAMPLE handle)
{
    Release(IdOf(handle));
}
auto AILCALL AIL_set_3D_sample_info(H3DSAMPLE handle, AILSOUNDINFO FAR* info) -> S32
{
    Sample& sample = gSamples.At(IdOf(handle));
    sample.data = info->data_ptr;
    sample.len = BytesOf(info->data_len);
    sample.rateHz = RateHz(static_cast<S32>(info->rate));
    constexpr int kSixteenBits = 16;
    sample.format = {.bits = std::cmp_equal(info->bits, kSixteenBits) ? Bits::Sixteen : Bits::Eight,
                     .layout = info->channels == 2 ? Layout::Stereo : Layout::Mono};
    return 1;
}
void AILCALL AIL_set_3D_sample_playback_rate(H3DSAMPLE handle, S32 rate)
{
    gSamples.At(IdOf(handle)).rateHz = RateHz(rate);
    Update(IdOf(handle));
}
void AILCALL AIL_set_3D_sample_volume(H3DSAMPLE handle, S32 volume)
{
    gSamples.At(IdOf(handle)).volume = Volume::Of(volume);
    Update(IdOf(handle));
}
void AILCALL AIL_set_3D_sample_loop_count(H3DSAMPLE handle, U32 loops)
{
    gSamples.At(IdOf(handle)).loops = LoopCountOf(static_cast<S32>(loops));
}
void AILCALL AIL_set_3D_sample_loop_block(H3DSAMPLE handle, S32 start, S32 end)
{
    SetLoopBlock(gSamples.At(IdOf(handle)), start, end);
}
void AILCALL AIL_set_3D_sample_float_distances(H3DSAMPLE handle, F32 maxDist, F32 minDist, F32, F32)
{
    PortAudio::Source3d& source = PlacementOf(gSamples.At(IdOf(handle)));
    source.maxDist = maxDist;
    source.minDist = minDist;
    Update(IdOf(handle));
}
// Relative to the listener: the game passes (x, 0, -y) from the sound to the player (sound_obj).
void AILCALL AIL_set_3D_position(H3DPOBJECT obj, F32 x, F32, F32 z)
{
    PortAudio::Source3d& source = PlacementOf(gSamples.At(IdOf(obj)));
    source.right = x;
    source.ahead = z;
    Update(IdOf(obj));
}
void AILCALL AIL_start_3D_sample(H3DSAMPLE handle)
{
    Start(IdOf(handle));
}
void AILCALL AIL_end_3D_sample(H3DSAMPLE handle)
{
    Stop(IdOf(handle));
}
auto AILCALL AIL_3D_sample_status(H3DSAMPLE handle) -> U32
{
    return StatusNow(IdOf(handle));
}

// Streams (speech, radio stations, music)
auto AILCALL AIL_open_stream(HDIGDRIVER /*unused*/, char FAR* filename, S32) -> HSTREAM
{
    std::array<char, kMaxPath> path{};
    NormalisePath(filename, path);
    const StreamId streamId = gStreams.Acquire(Stream{});
    if (!PortAudio::OpenStream(VoiceOf(streamId), path.data()))
    {
        gStreams.Release(streamId);
        return nullptr; // missing or unreadable file: the game handles a null stream
    }
    return StreamPool::HandleOf<HSTREAM>(streamId);
}
void AILCALL AIL_close_stream(HSTREAM handle)
{
    PortAudio::CloseStream(VoiceOf(IdOf(handle)));
    gStreams.Release(IdOf(handle));
}
void AILCALL AIL_start_stream(HSTREAM handle)
{
    PortAudio::PlayStream(VoiceOf(IdOf(handle)), gStreams.At(IdOf(handle)).loops);
}
auto AILCALL AIL_stream_status(HSTREAM handle) -> S32
{
    return PortAudio::StreamPlaying(VoiceOf(IdOf(handle))) ? SMP_PLAYING : SMP_DONE;
}
void AILCALL AIL_set_stream_loop_count(HSTREAM handle, S32 count)
{
    gStreams.At(IdOf(handle)).loops = LoopCountOf(count);
}
void AILCALL AIL_set_stream_ms_position(HSTREAM handle, S32 positionMs)
{
    PortAudio::SeekStream(VoiceOf(IdOf(handle)), PortAudio::Ms{static_cast<uint32_t>(std::max<S32>(positionMs, 0))});
}
void AILCALL AIL_stream_ms_position(HSTREAM handle, S32 FAR* total, S32 FAR* current)
{
    if (total != nullptr)
    {
        *total = static_cast<S32>(PortAudio::StreamLength(VoiceOf(IdOf(handle))).n);
    }
    if (current != nullptr)
    {
        *current = static_cast<S32>(PortAudio::StreamPosition(VoiceOf(IdOf(handle))).n);
    }
}
void AILCALL AIL_set_stream_playback_rate(HSTREAM handle, S32 rate)
{
    gStreams.At(IdOf(handle)).rateHz = RateHz(rate);
    Tune(IdOf(handle));
}
auto AILCALL AIL_stream_playback_rate(HSTREAM handle) -> S32
{
    return static_cast<S32>(gStreams.At(IdOf(handle)).rateHz.value_or(0));
}
void AILCALL AIL_set_stream_volume(HSTREAM handle, S32 volume)
{
    gStreams.At(IdOf(handle)).volume = Volume::Of(volume);
    Tune(IdOf(handle));
}
auto AILCALL AIL_stream_volume(HSTREAM handle) -> S32
{
    return gStreams.At(IdOf(handle)).volume.Miles();
}

// NOLINTEND(bugprone-easily-swappable-parameters,readability-non-const-parameter)
} // extern "C"
