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
#include "common/normalise_path.h"
#include "sound/audio.h"
#include "sound3d/sound3d.h"
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

extern "C" double gta2_port_now_ms();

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
    Id Acquire(const T& value)
    {
        const auto free = std::ranges::find_if(mSlots, [](const std::optional<T>& s) { return !s.has_value(); });
        GTA2_ASSERT(free != mSlots.end(), "all %zu handles of a pool taken", N);
        free->emplace(value);
        return Id{static_cast<size_t>(free - mSlots.begin())};
    }

    void Release(Id id)
    {
        At(id);
        mSlots[std::to_underlying(id)].reset();
    }

    T& At(Id id)
    {
        const size_t slot = std::to_underlying(id);
        GTA2_ASSERT(slot < N && mSlots[slot].has_value(), "handle %zu is not a live slot of a %zu-slot pool", slot + 1,
                    N);
        return *mSlots[slot];
    }

    template <typename Handle>
    static Id IdOf(Handle handle)
    {
        return Id{reinterpret_cast<uintptr_t>(handle) - 1}; // null wraps past N: At rejects it
    }

    template <typename Handle>
    static Handle HandleOf(Id id)
    {
        return reinterpret_cast<Handle>(uintptr_t{std::to_underlying(id)} + 1);
    }

  private:
    std::array<std::optional<T>, N> mSlots;
};

using PortAudio::Bytes;
using PortAudio::Frames;

struct Sample
{
    const void* data = nullptr;
    Bytes len{0};
    S32 rate = 22050;
    S32 format = DIG_F_MONO_16;
    S32 loops = 1;
    // Miles' loop block, in bytes of the PCM; no end loops to the PCM's end.
    Bytes loopStart{0};
    std::optional<Bytes> loopEnd = std::nullopt;
    S32 volume = 127;
    S32 pan = 64;
    // Wall-clock time of the last start, until stopped.
    std::optional<double> startedMs = std::nullopt;
    // 3D samples: placed around the listener by the sound3d slice. Miles axes: x right, z ahead, in blocks.
    bool is3d = false;
    F32 x = 0.0f;
    F32 z = 0.0f;
    F32 minDist = 1.0f;
    F32 maxDist = 16.0f;
};

struct Stream
{
    S32 loops = 1;
    S32 rate = 22050;
    S32 volume = 127;
};

// A sample handle plays on the mixer voice of its slot; a stream handle on the stream voice of its slot.
constexpr size_t kMaxSamples = PortAudio::kMaxSampleVoices;
constexpr size_t kMaxStreams = PortAudio::kMaxStreamVoices;
using SamplePool = HandlePool<SampleId, Sample, kMaxSamples>;
using StreamPool = HandlePool<StreamId, Stream, kMaxStreams>;
SamplePool gSamples;
StreamPool gStreams;

// Through the pool's check: a dead handle has no voice.
PortAudio::SampleVoice VoiceOf(SampleId id)
{
    gSamples.At(id);
    return PortAudio::SampleVoice{static_cast<uint8_t>(std::to_underlying(id))};
}

PortAudio::StreamVoice VoiceOf(StreamId id)
{
    gStreams.At(id);
    return PortAudio::StreamVoice{static_cast<uint8_t>(std::to_underlying(id))};
}

SampleId IdOf(HSAMPLE h)
{
    return SamplePool::IdOf(h);
}

SampleId IdOf(H3DSAMPLE h)
{
    return SamplePool::IdOf(h);
}

StreamId IdOf(HSTREAM h)
{
    return StreamPool::IdOf(h);
}

PortAudio::Bits BitsOf(const Sample& s)
{
    return (s.format & DIG_F_16BITS_MASK) ? PortAudio::Bits::Sixteen : PortAudio::Bits::Eight;
}

PortAudio::Layout LayoutOf(const Sample& s)
{
    return (s.format & DIG_F_STEREO_MASK) ? PortAudio::Layout::Stereo : PortAudio::Layout::Mono;
}

uint32_t BytesPerFrame(const Sample& s)
{
    return PortAudio::BytesPerFrame(BitsOf(s), LayoutOf(s));
}

U32 Status(const Sample& s, double nowMs)
{
    if (!s.startedMs)
    {
        return SMP_DONE;
    }
    if (s.loops == 0)
    {
        return SMP_PLAYING; // loops until ended
    }
    const Frames length = PortAudio::FramesIn(s.len, BytesPerFrame(s));
    const double ms = s.rate > 0 ? 1000.0 * length.n / s.rate * s.loops : 0;
    return nowMs - *s.startedMs < ms ? SMP_PLAYING : SMP_DONE;
}

U32 StatusNow(SampleId id)
{
    return Status(gSamples.At(id), gta2_port_now_ms());
}

static_assert(std::is_same_v<PortSound3d::SpeakerGains, PortAudio::SpeakerGains>);

PortAudio::Mix MixOf(const Sample& s)
{
    if (s.is3d)
    {
        return PortSound3d::Place(s.x, s.z, s.minDist, s.maxDist, s.volume, gta2_audio_output_channels());
    }
    return PortAudio::Panned(s.volume, s.pan);
}

std::optional<uint32_t> RateHz(S32 rate)
{
    return rate > 0 ? std::optional<uint32_t>{static_cast<uint32_t>(rate)} : std::nullopt;
}

// Miles loop count: 0 loops until ended.
PortAudio::Plays PlaysOf(S32 loops)
{
    return loops == 0 ? PortAudio::Plays{PortAudio::Forever{}} : PortAudio::Plays{static_cast<uint32_t>(std::max<S32>(loops, 1))};
}

PortAudio::PcmView PcmOf(const Sample& s)
{
    return {{static_cast<const uint8_t*>(s.data), s.data ? s.len.n : 0}, BitsOf(s), LayoutOf(s)};
}

// Miles' loop block in frames of a PCM `length` long (nullopt when empty). Offsets out of range fall back to Miles'
// defaults: the start to 0, the end (none, 0 or past the PCM) to the PCM's end.
constexpr std::optional<PortAudio::Loop> LoopOf(Frames length, Frames start, std::optional<Frames> end)
{
    const Frames e = end && *end > Frames{0} && *end <= length ? *end : length;
    const Frames s = start < e ? start : Frames{0};
    return e > Frames{0} ? std::optional{PortAudio::Loop{s, e}} : std::nullopt;
}
static_assert(LoopOf(Frames{100}, Frames{10}, std::nullopt)->end == Frames{100});
static_assert(LoopOf(Frames{100}, Frames{10}, Frames{200})->end == Frames{100});
static_assert(LoopOf(Frames{100}, Frames{60}, Frames{50})->start == Frames{0});
static_assert(!LoopOf(Frames{0}, Frames{0}, std::nullopt));

void Start(SampleId id)
{
    Sample& s = gSamples.At(id);
    s.startedMs = gta2_port_now_ms();
    const PortAudio::PcmView pcm = PcmOf(s);
    const std::optional<uint32_t> rate = RateHz(s.rate);
    const uint32_t bytesPerFrame = BytesPerFrame(s);
    const auto frames = [bytesPerFrame](Bytes bytes) { return PortAudio::FramesIn(bytes, bytesPerFrame); };
    const std::optional<PortAudio::Loop> loop = LoopOf(pcm.Length(), frames(s.loopStart), s.loopEnd.transform(frames));
    if (!rate || !loop)
    {
        return;
    }
    PortAudio::StartSample(VoiceOf(id), {pcm, *rate, PlaysOf(s.loops), *loop}, MixOf(s));
}

void Stop(SampleId id)
{
    Sample& s = gSamples.At(id);
    if (s.startedMs)
    {
        PortAudio::StopSample(VoiceOf(id));
    }
    s.startedMs.reset();
}

// Per channel per frame: one command, no clock. A voice that already ran out ignores it.
void Update(SampleId id)
{
    const Sample& s = gSamples.At(id);
    if (s.startedMs)
    {
        PortAudio::TuneSample(VoiceOf(id), RateHz(s.rate), MixOf(s));
    }
}

void Release(SampleId id)
{
    PortAudio::StopSample(VoiceOf(id));
    gSamples.Release(id);
}

// Miles byte offsets; an end of -1 is the PCM's end.
void SetLoopBlock(Sample& s, S32 start, S32 end)
{
    s.loopStart = Bytes{static_cast<uint32_t>(std::max<S32>(start, 0))};
    s.loopEnd = end < 0 ? std::nullopt : std::optional{Bytes{static_cast<uint32_t>(end)}};
}

void Tune(StreamId id)
{
    const Stream& s = gStreams.At(id);
    PortAudio::TuneStream(VoiceOf(id), RateHz(s.rate), std::clamp<S32>(s.volume, 0, 127) / 127.0f);
}

int gDriver;
} // namespace

extern "C" {

S32 AILCALL AIL_startup(void)
{
    return 1;
}
void AILCALL AIL_shutdown(void)
{
}
S32 AILCALL AIL_set_preference(U32, S32 value)
{
    return value;
}
void AILCALL AIL_delay(S32)
{
}
void FAR* AILCALL AIL_mem_alloc_lock(U32 size)
{
    return malloc(size);
}
void AILCALL AIL_mem_free_lock(void FAR* p)
{
    PortAudio::Sync(); // the sound bank: no voice reads it any more
    free(p);
}
S32 AILCALL AIL_waveOutOpen(HDIGDRIVER FAR* drvr, LPHWAVEOUT FAR*, S32, LPWAVEFORMAT)
{
    *drvr = reinterpret_cast<HDIGDRIVER>(&gDriver);
    gta2_audio_set_master_volume(127);
    gta2_audio_set_paused(0);
    return 0;
}
void AILCALL AIL_waveOutClose(HDIGDRIVER)
{
}
S32 AILCALL AIL_digital_handle_release(HDIGDRIVER)
{
    return 1;
}
S32 AILCALL AIL_digital_handle_reacquire(HDIGDRIVER)
{
    return 1;
}
void AILCALL AIL_set_digital_master_volume(HDIGDRIVER, S32 volume)
{
    gta2_audio_set_master_volume(volume);
}

// 2D samples
HSAMPLE AILCALL AIL_allocate_sample_handle(HDIGDRIVER)
{
    return SamplePool::HandleOf<HSAMPLE>(gSamples.Acquire(Sample{}));
}
void AILCALL AIL_release_sample_handle(HSAMPLE S)
{
    if (!S) return;
    Release(IdOf(S));
}
void AILCALL AIL_init_sample(HSAMPLE S)
{
    if (!S) return;
    Stop(IdOf(S));
    gSamples.At(IdOf(S)) = Sample{};
}
void AILCALL AIL_set_sample_address(HSAMPLE S, void FAR* start, U32 len)
{
    Sample& s = gSamples.At(IdOf(S));
    s.data = start;
    s.len = Bytes{len};
    s.loopStart = Bytes{0};
    s.loopEnd.reset();
}
void AILCALL AIL_set_sample_type(HSAMPLE S, S32 format, U32)
{
    gSamples.At(IdOf(S)).format = format;
}
void AILCALL AIL_set_sample_playback_rate(HSAMPLE S, S32 rate)
{
    gSamples.At(IdOf(S)).rate = rate;
    Update(IdOf(S));
}
void AILCALL AIL_set_sample_volume(HSAMPLE S, S32 volume)
{
    gSamples.At(IdOf(S)).volume = volume;
    Update(IdOf(S));
}
void AILCALL AIL_set_sample_pan(HSAMPLE S, S32 pan)
{
    gSamples.At(IdOf(S)).pan = pan;
    Update(IdOf(S));
}
void AILCALL AIL_set_sample_loop_count(HSAMPLE S, S32 count)
{
    gSamples.At(IdOf(S)).loops = count;
}
void AILCALL AIL_set_sample_loop_block(HSAMPLE S, S32 start, S32 end)
{
    SetLoopBlock(gSamples.At(IdOf(S)), start, end);
}
void AILCALL AIL_start_sample(HSAMPLE S)
{
    Start(IdOf(S));
}
void AILCALL AIL_end_sample(HSAMPLE S)
{
    Stop(IdOf(S));
}
U32 AILCALL AIL_sample_status(HSAMPLE S)
{
    return StatusNow(IdOf(S));
}

// 3D samples. With the sound3d slice compiled in, one provider is offered under the name the game looks for
// (cSampleManager::Init3DProvider); without it, none, and the game keeps its 2D sound.
S32 AILCALL AIL_enumerate_3D_providers(HPROENUM FAR* next, HPROVIDER FAR* dest, C8 FAR* FAR* name)
{
    static C8 kName[] = "Microsoft DirectSound3D hardware support";
    if (*next != 0 || !PortSound3d::Available())
    {
        return 0;
    }
    *next = 1;
    *dest = 1;
    *name = kName;
    return 1;
}
M3DRESULT AILCALL AIL_open_3D_provider(HPROVIDER)
{
    return PortSound3d::Available() ? M3D_NOERR : 1;
}
void AILCALL AIL_close_3D_provider(HPROVIDER)
{
}
void AILCALL AIL_3D_provider_attribute(HPROVIDER, C8 FAR* name, void FAR* value)
{
    // The game reads this into one byte (Init3DProvider's u8 count), so only one is written.
    if (value && strcmp(name, "Maximum supported samples") == 0)
    {
        *static_cast<U8*>(value) = static_cast<U8>(PortAudio::kGame3dChannels);
    }
}
void AILCALL AIL_set_3D_provider_preference(HPROVIDER, C8 FAR*, void FAR*)
{
}
H3DSAMPLE AILCALL AIL_allocate_3D_sample_handle(HPROVIDER)
{
    return SamplePool::HandleOf<H3DSAMPLE>(gSamples.Acquire(Sample{.is3d = true}));
}
void AILCALL AIL_release_3D_sample_handle(H3DSAMPLE S)
{
    Release(IdOf(S));
}
S32 AILCALL AIL_set_3D_sample_info(H3DSAMPLE S, AILSOUNDINFO FAR* info)
{
    Sample& s = gSamples.At(IdOf(S));
    s.data = info->data_ptr;
    s.len = Bytes{info->data_len};
    s.rate = info->rate;
    s.format = (info->bits == 16 ? DIG_F_16BITS_MASK : 0) | (info->channels == 2 ? DIG_F_STEREO_MASK : 0);
    return 1;
}
void AILCALL AIL_set_3D_sample_playback_rate(H3DSAMPLE S, S32 rate)
{
    gSamples.At(IdOf(S)).rate = rate;
    Update(IdOf(S));
}
void AILCALL AIL_set_3D_sample_volume(H3DSAMPLE S, S32 volume)
{
    gSamples.At(IdOf(S)).volume = volume;
    Update(IdOf(S));
}
void AILCALL AIL_set_3D_sample_loop_count(H3DSAMPLE S, U32 loops)
{
    gSamples.At(IdOf(S)).loops = static_cast<S32>(loops);
}
void AILCALL AIL_set_3D_sample_loop_block(H3DSAMPLE S, S32 start, S32 end)
{
    SetLoopBlock(gSamples.At(IdOf(S)), start, end);
}
void AILCALL AIL_set_3D_sample_float_distances(H3DSAMPLE S, F32 maxDist, F32 minDist, F32, F32)
{
    Sample& s = gSamples.At(IdOf(S));
    s.maxDist = maxDist;
    s.minDist = minDist;
    Update(IdOf(S));
}
// Relative to the listener: the game passes (x, 0, -y) from the sound to the player (sound_obj).
void AILCALL AIL_set_3D_position(H3DPOBJECT obj, F32 x, F32, F32 z)
{
    Sample& s = gSamples.At(IdOf(obj));
    s.x = x;
    s.z = z;
    Update(IdOf(obj));
}
void AILCALL AIL_start_3D_sample(H3DSAMPLE S)
{
    Start(IdOf(S));
}
void AILCALL AIL_end_3D_sample(H3DSAMPLE S)
{
    Stop(IdOf(S));
}
U32 AILCALL AIL_3D_sample_status(H3DSAMPLE S)
{
    return StatusNow(IdOf(S));
}

// Streams (speech, radio stations, music)
HSTREAM AILCALL AIL_open_stream(HDIGDRIVER, char FAR* filename, S32)
{
    std::array<char, kMaxPath> path;
    NormalisePath(filename, path);
    const StreamId id = gStreams.Acquire(Stream{});
    if (!PortAudio::OpenStream(VoiceOf(id), path.data()))
    {
        gStreams.Release(id);
        return nullptr; // missing or unreadable file: the game handles a null stream
    }
    return StreamPool::HandleOf<HSTREAM>(id);
}
void AILCALL AIL_close_stream(HSTREAM s)
{
    PortAudio::CloseStream(VoiceOf(IdOf(s)));
    gStreams.Release(IdOf(s));
}
void AILCALL AIL_start_stream(HSTREAM s)
{
    PortAudio::PlayStream(VoiceOf(IdOf(s)), PlaysOf(gStreams.At(IdOf(s)).loops));
}
S32 AILCALL AIL_stream_status(HSTREAM s)
{
    return PortAudio::StreamPlaying(VoiceOf(IdOf(s))) ? SMP_PLAYING : SMP_DONE;
}
void AILCALL AIL_set_stream_loop_count(HSTREAM s, S32 count)
{
    gStreams.At(IdOf(s)).loops = count;
}
void AILCALL AIL_set_stream_ms_position(HSTREAM s, S32 ms)
{
    PortAudio::SeekStream(VoiceOf(IdOf(s)), PortAudio::Ms{static_cast<uint32_t>(std::max<S32>(ms, 0))});
}
void AILCALL AIL_stream_ms_position(HSTREAM s, S32 FAR* total, S32 FAR* current)
{
    if (total)
    {
        *total = static_cast<S32>(PortAudio::StreamLength(VoiceOf(IdOf(s))).n);
    }
    if (current)
    {
        *current = static_cast<S32>(PortAudio::StreamPosition(VoiceOf(IdOf(s))).n);
    }
}
void AILCALL AIL_set_stream_playback_rate(HSTREAM s, S32 rate)
{
    gStreams.At(IdOf(s)).rate = rate;
    Tune(IdOf(s));
}
S32 AILCALL AIL_stream_playback_rate(HSTREAM s)
{
    return gStreams.At(IdOf(s)).rate;
}
void AILCALL AIL_set_stream_volume(HSTREAM s, S32 volume)
{
    gStreams.At(IdOf(s)).volume = volume;
    Tune(IdOf(s));
}
S32 AILCALL AIL_stream_volume(HSTREAM s)
{
    return gStreams.At(IdOf(s)).volume;
}

} // extern "C"
