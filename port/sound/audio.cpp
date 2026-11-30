// Native Android AAudio mixer for GTA2 (SFX samples + PCM / IMA ADPCM WAV streams).
#include "sound/audio.h"
#include "common/alloc_check.h"
#include "common/gta2_assert.h"
#include "common/spsc_ring.h"

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>
#include <utility>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_AUDIO", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_AUDIO", __VA_ARGS__)

namespace PortAudio
{
namespace
{
// Frames mixed per pass; a callback asking for more is mixed in several passes.
constexpr int kMixFrames = 2048;
// A logic step sends about 100 (volume, pan, rate and place for each channel); the audio thread drains the ring
// every 10-20 ms.
constexpr size_t kMaxAudioCommands = 1024;
// Decoded frames buffered per stream voice: about 3 s at 22.05 kHz, so music outlasts a long game-thread stall.
constexpr uint32_t kMaxStreamFrames = 65536;
static_assert((kMaxStreamFrames & (kMaxStreamFrames - 1)) == 0, "the ring slot is the frame & (capacity - 1)");
// Frames decoded on opening or seeking a stream, before the next refresh tops it up.
constexpr uint32_t kStreamLeadFrames = 8192;
// Frames decoded per stream per refresh: more than a stream plays in a 30 Hz refresh at 2x speed and 48 kHz.
constexpr uint32_t kMaxPumpFrames = 4096;
// Bytes read from a WAV at a time: one IMA ADPCM block, or a run of PCM frames.
constexpr uint32_t kMaxReadBytes = 4096;
// What one read decodes to, at most: an IMA ADPCM mono block of kMaxReadBytes.
constexpr size_t kMaxUnitSamples = 8192;
// Chunks looked at in a WAV header before giving up on finding its data.
constexpr int kMaxWavChunks = 64;

enum class Transport : uint8_t
{
    Stopped,
    Playing,
};

constexpr size_t ChannelsOf(Layout layout)
{
    switch (layout)
    {
    case Layout::Mono:
        return 1;
    case Layout::Stereo:
        return 2;
    }
    std::unreachable();
}

// What the audio thread plays on a sample voice.
struct SampleTrack
{
    PcmView pcm;
    uint32_t rateHz;
    Plays plays;
    uint32_t loopStart;
    uint32_t loopEnd;
    Mix mix;
    double frame; // fractional: stepped by rateHz / the output's rate
    Transport transport;
};

// What the audio thread plays on a stream voice: its StreamBuffer, from `frame` on.
struct StreamTrack
{
    Layout layout;
    uint32_t rateHz;
    Stereo gains;
    double frame; // on the stream's timeline, fractional like SampleTrack::frame
    Transport transport;
};

// Commands from the game thread to the audio thread.
namespace Cmd
{
struct StartSample
{
    SampleVoice voice;
    Sound sound;
    Mix mix;
};
struct TuneSample
{
    SampleVoice voice;
    std::optional<uint32_t> rateHz;
    Mix mix;
};
struct StopSample
{
    SampleVoice voice;
};
// A stream on its voice, stopped at the start of its timeline.
struct LoadStream
{
    StreamVoice voice;
    Layout layout;
    uint32_t rateHz;
};
struct PlayStream
{
    StreamVoice voice;
};
struct TuneStream
{
    StreamVoice voice;
    std::optional<uint32_t> rateHz;
    Stereo gains;
};
// Empties the voice: its buffer is not read again.
struct StopStream
{
    StreamVoice voice;
};
} // namespace Cmd
using Command = std::variant<Cmd::StartSample, Cmd::TuneSample, Cmd::StopSample, Cmd::LoadStream, Cmd::PlayStream,
                             Cmd::TuneStream, Cmd::StopStream>;

// A stream's decoded PCM: a ring over its timeline, the frames since it was opened or last sought. The game thread
// writes frames up to `written` without overwriting any the audio thread has not read (PublishedStream::frame);
// the audio thread reads frames below `written`.
struct StreamBuffer
{
    std::array<int16_t, size_t{kMaxStreamFrames} * 2> pcm; // interleaved by layout
    std::atomic<uint64_t> written{0};                      // stored after the frames it covers
    std::atomic<bool> complete{false};                     // no frame past `written` will come; stored after it
};

// What the game thread last heard of a stream voice.
struct StreamState
{
    Transport transport;
    uint64_t frame; // timeline
};

struct PublishedStream
{
    std::atomic<Transport> transport{Transport::Stopped};
    // The next timeline frame to play: frames before it are read and may be overwritten.
    std::atomic<uint64_t> frame{0};
    // Mixing passes that found the stream's buffer empty before its end.
    std::atomic<uint32_t> underruns{0};
};

// Owned by whoever holds gMixer: the audio callback, or the game thread inside WithMixer.
std::array<std::optional<SampleTrack>, kMaxSampleVoices> gSampleTracks;
std::array<std::optional<StreamTrack>, kMaxStreamVoices> gStreamTracks;
// Set while the tracks are being mixed or changed. The callback never waits for it: if the game thread holds it,
// that callback is silent.
std::atomic_flag gMixer;
SpscRing<Command, kMaxAudioCommands> gCommands;
// Commands applied so far, stored after the voices they changed were mixed and published.
std::atomic<uint64_t> gApplied{0};
std::array<PublishedStream, kMaxStreamVoices> gPublished;
std::array<StreamBuffer, kMaxStreamVoices> gStreamBuffers;

std::atomic<float> gMasterVol{1.0f};
AAudioStream* gOutStream = nullptr;
// The open stream's rate, the device's own (asking for another puts a resampler and the slow path in between).
std::atomic<int> gOutRate{48000};
int gOutChannels = 2; // of the open stream; set before it opens (gta2_audio_set_output_channels)

enum class Encoding : uint8_t
{
    Pcm8, // unsigned
    Pcm16,
    ImaAdpcm,
};

struct WavFormat
{
    Encoding encoding;
    Layout layout;
    uint32_t rateHz;
    off_t dataOffset;
    uint32_t totalFrames; // > 0
    // A read unit: one IMA ADPCM block or a run of PCM frames, decoded whole; the last one may be short.
    uint32_t unitFrames;
    uint32_t unitBytes;
};

// Game thread only.
struct StreamFile
{
    int fd;
    WavFormat format;
    uint32_t baseFrame; // the file frame at timeline frame 0
    uint32_t nextFrame; // the file frame decoded next
    Plays plays;        // passes left, the one being decoded included
    // The stream as the game thread last left it, until the audio thread has applied command `seq`.
    uint64_t seq;
    StreamState expected;
};
std::array<std::optional<StreamFile>, kMaxStreamVoices> gFiles;
uint64_t gPushed = 0;

size_t Index(SampleVoice v)
{
    const size_t index = std::to_underlying(v);
    GTA2_ASSERT(index < kMaxSampleVoices, "sample voice %zu past kMaxSampleVoices", index);
    return index;
}

size_t Index(StreamVoice v)
{
    const size_t index = std::to_underlying(v);
    GTA2_ASSERT(index < kMaxStreamVoices, "stream voice %zu past kMaxStreamVoices", index);
    return index;
}

// The pass after the one just finished, or nullopt when that was the last.
std::optional<Plays> NextPass(Plays plays)
{
    return std::visit(
        [](auto p) -> std::optional<Plays> {
            if constexpr (std::is_same_v<decltype(p), Forever>)
            {
                return Plays{p};
            }
            else
            {
                return p > 1 ? std::optional<Plays>{p - 1} : std::nullopt;
            }
        },
        plays);
}

template <Bits B>
float SampleAt(const uint8_t* bytes, size_t i)
{
    if constexpr (B == Bits::Eight)
    {
        return (static_cast<int>(bytes[i]) - 128) * (1.0f / 128.0f);
    }
    else
    {
        int16_t v = 0;
        std::memcpy(&v, bytes + i * 2, 2); // bank offsets need not be even
        return v * (1.0f / 32768.0f);
    }
}

template <Bits B, Layout L>
std::pair<float, float> FrameAt(const uint8_t* bytes, uint32_t frame)
{
    if constexpr (L == Layout::Mono)
    {
        const float v = SampleAt<B>(bytes, frame);
        return {v, v};
    }
    else
    {
        return {SampleAt<B>(bytes, size_t{frame} * 2), SampleAt<B>(bytes, size_t{frame} * 2 + 1)};
    }
}

// Adds one frame into out (nch floats).
template <typename Gains>
void AddFrame(float* out, float l, float r, const Gains& gains, int nch)
{
    if constexpr (std::is_same_v<Gains, Stereo>)
    {
        out[0] += l * gains.left;
        out[1] += r * gains.right;
    }
    else
    {
        const float mono = 0.5f * (l + r);
        for (int c = 0; c < nch; ++c)
        {
            out[c] += mono * gains[static_cast<size_t>(c)];
        }
    }
}

// Adds frames [0, frames) of the track into mix (frames * nch floats), advancing it.
template <Bits B, Layout L, typename Gains>
void MixFrames(SampleTrack& t, const Gains& gains, float* mix, int frames, int nch, double step)
{
    const uint8_t* bytes = t.pcm.bytes.data();
    for (int i = 0; i < frames; ++i)
    {
        if (static_cast<uint32_t>(t.frame) >= t.loopEnd)
        {
            const std::optional<Plays> next = NextPass(t.plays);
            if (!next)
            {
                t.transport = Transport::Stopped;
                return;
            }
            t.plays = *next;
            t.frame = t.loopStart;
        }
        // In range: loopStart < loopEnd <= the PCM's frames, checked when the track was set.
        const auto [l, r] = FrameAt<B, L>(bytes, static_cast<uint32_t>(t.frame));
        AddFrame(mix + static_cast<ptrdiff_t>(i) * nch, l, r, gains, nch);
        t.frame += step;
    }
}

template <Bits B, typename Gains>
void MixLayout(SampleTrack& t, const Gains& gains, float* mix, int frames, int nch, double step)
{
    switch (t.pcm.layout)
    {
    case Layout::Mono:
        MixFrames<B, Layout::Mono>(t, gains, mix, frames, nch, step);
        return;
    case Layout::Stereo:
        MixFrames<B, Layout::Stereo>(t, gains, mix, frames, nch, step);
        return;
    }
}

void MixSample(SampleTrack& t, float* mix, int frames, int nch, double outRate)
{
    const double step = t.rateHz / outRate;
    std::visit(
        [&](const auto& gains) {
            switch (t.pcm.bits)
            {
            case Bits::Eight:
                MixLayout<Bits::Eight>(t, gains, mix, frames, nch, step);
                return;
            case Bits::Sixteen:
                MixLayout<Bits::Sixteen>(t, gains, mix, frames, nch, step);
                return;
            }
        },
        t.mix);
}

// Adds frames [0, frames) of the stream into mix, advancing it while its buffer has frames.
template <Layout L>
void MixStreamFrames(StreamTrack& t, const StreamBuffer& b, PublishedStream& p, float* mix, int frames, int nch,
                     double step)
{
    constexpr size_t kChannels = ChannelsOf(L);
    // `complete` first: once it reads true, `written` is final.
    const bool complete = b.complete.load(std::memory_order_acquire);
    const uint64_t written = b.written.load(std::memory_order_acquire);
    for (int i = 0; i < frames; ++i)
    {
        const auto frame = static_cast<uint64_t>(t.frame);
        if (frame >= written)
        {
            if (complete)
            {
                t.transport = Transport::Stopped;
            }
            else
            {
                p.underruns.fetch_add(1, std::memory_order_relaxed);
            }
            return;
        }
        const size_t slot = (frame & (kMaxStreamFrames - 1)) * kChannels;
        const float l = b.pcm[slot] * (1.0f / 32768.0f);
        const float r = kChannels == 1 ? l : b.pcm[slot + 1] * (1.0f / 32768.0f);
        AddFrame(mix + static_cast<ptrdiff_t>(i) * nch, l, r, t.gains, nch);
        t.frame += step;
    }
}

void MixStream(StreamTrack& t, const StreamBuffer& b, PublishedStream& p, float* mix, int frames, int nch,
               double outRate)
{
    const double step = t.rateHz / outRate;
    switch (t.layout)
    {
    case Layout::Mono:
        MixStreamFrames<Layout::Mono>(t, b, p, mix, frames, nch, step);
        return;
    case Layout::Stereo:
        MixStreamFrames<Layout::Stereo>(t, b, p, mix, frames, nch, step);
        return;
    }
}

void AssertLoop(const PcmView& pcm, uint32_t loopStart, uint32_t loopEnd)
{
    GTA2_ASSERT(loopStart < loopEnd && loopEnd <= pcm.Frames(), "loop [%u, %u) outside %u frames", loopStart, loopEnd,
                pcm.Frames());
}

template <class... Fs>
struct Overloaded : Fs...
{
    using Fs::operator()...;
};

void Apply(const Command& command)
{
    std::visit(Overloaded{
                   [](const Cmd::StartSample& c) {
                       gSampleTracks[Index(c.voice)] =
                           SampleTrack{c.sound.pcm,     c.sound.rateHz, c.sound.plays, c.sound.loopStart,
                                       c.sound.loopEnd, c.mix,          0.0,           Transport::Playing};
                   },
                   [](const Cmd::TuneSample& c) {
                       if (std::optional<SampleTrack>& t = gSampleTracks[Index(c.voice)])
                       {
                           t->rateHz = c.rateHz.value_or(t->rateHz);
                           t->mix = c.mix;
                       }
                   },
                   [](const Cmd::StopSample& c) { gSampleTracks[Index(c.voice)].reset(); },
                   [](const Cmd::LoadStream& c) {
                       gStreamTracks[Index(c.voice)] =
                           StreamTrack{c.layout, c.rateHz, Stereo{1.0f, 1.0f}, 0.0, Transport::Stopped};
                   },
                   [](const Cmd::PlayStream& c) {
                       if (std::optional<StreamTrack>& t = gStreamTracks[Index(c.voice)])
                       {
                           t->transport = Transport::Playing;
                       }
                   },
                   [](const Cmd::TuneStream& c) {
                       if (std::optional<StreamTrack>& t = gStreamTracks[Index(c.voice)])
                       {
                           t->rateHz = c.rateHz.value_or(t->rateHz);
                           t->gains = c.gains;
                       }
                   },
                   [](const Cmd::StopStream& c) { gStreamTracks[Index(c.voice)].reset(); },
               },
               command);
}

// The caller holds gMixer. Returns how many commands were applied; the caller stores gApplied once the voices
// are published.
uint64_t ApplyCommands()
{
    uint64_t applied = 0;
    for (; applied < kMaxAudioCommands; ++applied)
    {
        const std::optional<Command> command = gCommands.TryPop();
        if (!command)
        {
            break;
        }
        Apply(*command);
    }
    return applied;
}

// The caller holds gMixer.
void PublishStreams(uint64_t applied)
{
    for (size_t i = 0; i < kMaxStreamVoices; ++i)
    {
        const std::optional<StreamTrack>& t = gStreamTracks[i];
        gPublished[i].transport.store(t ? t->transport : Transport::Stopped, std::memory_order_relaxed);
        gPublished[i].frame.store(t ? static_cast<uint64_t>(t->frame) : 0, std::memory_order_release);
    }
    gApplied.store(gApplied.load(std::memory_order_relaxed) + applied, std::memory_order_release);
}

// The audio thread: no allocation, no waiting.
aaudio_data_callback_result_t AudioCallback(AAudioStream*, void*, void* audioData, int32_t numFrames)
{
    static std::array<float, size_t{kMixFrames} * kMaxOutChannels> mix;
    const AllocCheck::Counts allocsBefore = AllocCheck::ThisThread();
    auto* out = static_cast<int16_t*>(audioData);
    const int nch = gOutChannels;
    if (gMixer.test_and_set(std::memory_order_acquire))
    {
        std::fill_n(out, static_cast<size_t>(numFrames) * nch, int16_t{0});
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    const uint64_t applied = ApplyCommands();
    const double outRate = gOutRate.load(std::memory_order_relaxed);
    const float master = gMasterVol.load(std::memory_order_relaxed);
    for (int done = 0; done < numFrames;)
    {
        const int frames = std::min(numFrames - done, kMixFrames);
        std::fill_n(mix.begin(), static_cast<size_t>(frames) * nch, 0.0f);
        for (std::optional<SampleTrack>& t : gSampleTracks)
        {
            if (t && t->transport == Transport::Playing)
            {
                MixSample(*t, mix.data(), frames, nch, outRate);
            }
        }
        for (size_t i = 0; i < kMaxStreamVoices; ++i)
        {
            if (std::optional<StreamTrack>& t = gStreamTracks[i]; t && t->transport == Transport::Playing)
            {
                MixStream(*t, gStreamBuffers[i], gPublished[i], mix.data(), frames, nch, outRate);
            }
        }
        int16_t* dst = out + static_cast<ptrdiff_t>(done) * nch;
        for (int i = 0; i < frames * nch; ++i)
        {
            dst[i] = static_cast<int16_t>(std::clamp(mix[static_cast<size_t>(i)] * master, -1.0f, 1.0f) * 32767.0f);
        }
        done += frames;
    }
    PublishStreams(applied);
    gMixer.clear(std::memory_order_release);
    AllocCheck::AssertNoneSince(allocsBefore, "audio callback");
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

// Runs f on the game thread while the callback is not mixing, after every command sent so far was applied; the
// voices are published after f. Waits at most for the mixing pass in progress.
template <typename F>
void WithMixer(F&& f)
{
    while (gMixer.test_and_set(std::memory_order_acquire))
    {
        std::this_thread::yield(); // the callback is mixing: at most one pass
    }
    const uint64_t applied = ApplyCommands();
    f();
    PublishStreams(applied);
    GTA2_ASSERT(gApplied.load(std::memory_order_relaxed) == gPushed, "%llu of %llu audio commands applied",
                static_cast<unsigned long long>(gApplied.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(gPushed));
    gMixer.clear(std::memory_order_release);
}

// Returns the command's sequence number: it has been applied once gApplied reaches it.
uint64_t Push(const Command& command)
{
    if (!gCommands.TryPush(command))
    {
        // Nothing drains the ring while the output is paused, closed or disconnected.
        static bool logged = false;
        if (!logged)
        {
            LOGI("Audio command ring full (%zu): applying commands on the game thread", kMaxAudioCommands);
            logged = true;
        }
        Sync();
        GTA2_ASSERT(gCommands.TryPush(command), "audio command ring full right after Sync");
    }
    return ++gPushed;
}

StreamFile& Opened(StreamVoice voice)
{
    const size_t index = Index(voice);
    GTA2_ASSERT(gFiles[index].has_value(), "stream voice %zu is not open", index);
    std::optional<StreamFile>& f = gFiles[index];
    return *f;
}

StreamState Current(StreamVoice voice)
{
    const StreamFile& f = Opened(voice);
    if (gApplied.load(std::memory_order_acquire) < f.seq)
    {
        return f.expected;
    }
    const PublishedStream& p = gPublished[Index(voice)];
    return {p.transport.load(std::memory_order_relaxed), p.frame.load(std::memory_order_relaxed)};
}

// IMA ADPCM tables
constexpr std::array<int, 16> kImaIndexTable = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
constexpr std::array<int, 89> kImaStepTable = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

struct ImaChannel
{
    int predictor;
    int stepIdx; // 0..88
};

inline int16_t ImaStep(uint8_t nibble, ImaChannel& c)
{
    const int step = kImaStepTable[static_cast<size_t>(c.stepIdx)];
    int diff = step >> 3;
    if (nibble & 1) diff += step >> 2;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 4) diff += step;
    c.predictor = std::clamp((nibble & 8) != 0 ? c.predictor - diff : c.predictor + diff, -32768, 32767);
    c.stepIdx = std::clamp(c.stepIdx + kImaIndexTable[nibble & 0xF], 0, 88);
    return static_cast<int16_t>(c.predictor);
}

constexpr uint32_t ImaBlockFrames(uint32_t blockAlign, Layout layout)
{
    switch (layout)
    {
    case Layout::Mono:
        return 1 + (blockAlign - 4) * 2; // a header frame, then two per byte
    case Layout::Stereo:
        return 1 + (blockAlign - 8) / 8 * 8; // a header frame, then eight per 8-byte group (4 left, 4 right)
    }
    std::unreachable();
}
static_assert(ImaBlockFrames(kMaxReadBytes, Layout::Mono) <= kMaxUnitSamples);
static_assert(ImaBlockFrames(kMaxReadBytes, Layout::Stereo) * 2 <= kMaxUnitSamples);
static_assert(kMaxUnitSamples <= kMaxStreamFrames, "a whole unit fits in an empty stream buffer");

// Decodes one IMA ADPCM block into out (interleaved); returns the samples written.
size_t DecodeImaBlock(std::span<const uint8_t> block, Layout layout, std::span<int16_t, kMaxUnitSamples> out)
{
    const size_t channels = ChannelsOf(layout);
    std::array<ImaChannel, 2> state{};
    size_t n = 0;
    for (size_t c = 0; c < channels; ++c)
    {
        int16_t p = 0;
        std::memcpy(&p, block.data() + c * 4, 2);
        state[c] = {p, std::clamp<int>(block[c * 4 + 2], 0, 88)};
        out[n++] = p;
    }
    const std::span<const uint8_t> body = block.subspan(channels * 4);
    switch (layout)
    {
    case Layout::Mono:
        for (const uint8_t byte : body)
        {
            out[n++] = ImaStep(byte & 0xF, state[0]);
            out[n++] = ImaStep(byte >> 4, state[0]);
        }
        break;
    case Layout::Stereo:
        for (size_t g = 0; g + 8 <= body.size(); g += 8)
        {
            // Four bytes of left nibbles, then four of right: eight frames.
            for (size_t i = 0; i < 4; ++i)
            {
                const uint8_t left = body[g + i];
                const uint8_t right = body[g + 4 + i];
                out[n + i * 4] = ImaStep(left & 0xF, state[0]);
                out[n + i * 4 + 2] = ImaStep(left >> 4, state[0]);
                out[n + i * 4 + 1] = ImaStep(right & 0xF, state[1]);
                out[n + i * 4 + 3] = ImaStep(right >> 4, state[1]);
            }
            n += 16;
        }
        break;
    }
    return n;
}

// Decodes one read unit into out (interleaved 16-bit); returns the samples written.
size_t DecodeUnit(const WavFormat& format, std::span<const uint8_t> bytes, std::span<int16_t, kMaxUnitSamples> out)
{
    switch (format.encoding)
    {
    case Encoding::Pcm8:
        std::ranges::transform(bytes, out.begin(),
                               [](uint8_t b) { return static_cast<int16_t>((static_cast<int>(b) - 128) << 8); });
        return bytes.size();
    case Encoding::Pcm16:
        std::memcpy(out.data(), bytes.data(), bytes.size() & ~size_t{1});
        return bytes.size() / 2;
    case Encoding::ImaAdpcm:
        return DecodeImaBlock(bytes, format.layout, out);
    }
    std::unreachable();
}

struct FmtChunk
{
    uint16_t audioFormat;
    uint16_t channels;
    uint32_t rateHz;
    uint16_t blockAlign;
    uint16_t bitsPerSample;
};

std::optional<WavFormat> FormatOf(const FmtChunk& fmt, off_t dataOffset, uint32_t dataBytes)
{
    if (fmt.channels == 0 || fmt.channels > 2 || fmt.rateHz == 0)
    {
        return std::nullopt;
    }
    const Layout layout = fmt.channels == 1 ? Layout::Mono : Layout::Stereo;
    const auto format = [&](Encoding encoding, uint32_t totalFrames, uint32_t unitFrames,
                            uint32_t unitBytes) -> std::optional<WavFormat> {
        if (totalFrames == 0)
        {
            return std::nullopt;
        }
        return WavFormat{encoding, layout, fmt.rateHz, dataOffset, totalFrames, unitFrames, unitBytes};
    };
    if (fmt.audioFormat == 1 && (fmt.bitsPerSample == 8 || fmt.bitsPerSample == 16))
    {
        const uint32_t bytesPerFrame = fmt.channels * fmt.bitsPerSample / 8u;
        const uint32_t unitFrames = kMaxReadBytes / bytesPerFrame;
        return format(fmt.bitsPerSample == 8 ? Encoding::Pcm8 : Encoding::Pcm16, dataBytes / bytesPerFrame, unitFrames,
                      unitFrames * bytesPerFrame);
    }
    if (fmt.audioFormat == 0x11 && fmt.blockAlign >= 4u * fmt.channels && fmt.blockAlign <= kMaxReadBytes)
    {
        const uint32_t blockFrames = ImaBlockFrames(fmt.blockAlign, layout);
        return format(Encoding::ImaAdpcm, dataBytes / fmt.blockAlign * blockFrames, blockFrames, fmt.blockAlign);
    }
    return std::nullopt;
}

struct Unit
{
    off_t offset; // in the file
    uint32_t bytes;
    uint32_t firstFrame;
    uint32_t frames;
};

// The read unit holding a file frame below format.totalFrames.
Unit UnitAt(const WavFormat& format, uint32_t frame)
{
    const uint32_t index = frame / format.unitFrames;
    const uint32_t first = index * format.unitFrames;
    const uint32_t frames = std::min(format.unitFrames, format.totalFrames - first);
    const uint32_t bytes = format.encoding == Encoding::ImaAdpcm ? format.unitBytes
                                                                 : frames * (format.unitBytes / format.unitFrames);
    return {format.dataOffset + static_cast<off_t>(index) * format.unitBytes, bytes, first, frames};
}

template <size_t N>
bool ReadAt(int fd, std::array<uint8_t, N>& out, off_t offset)
{
    return pread(fd, out.data(), N, offset) == static_cast<ssize_t>(N);
}

std::optional<WavFormat> ReadFormat(int fd)
{
    struct stat st{};
    std::array<uint8_t, 12> riff{};
    if (fstat(fd, &st) != 0 || !ReadAt(fd, riff, 0) || std::memcmp(riff.data(), "RIFF", 4) != 0 ||
        std::memcmp(riff.data() + 8, "WAVE", 4) != 0)
    {
        return std::nullopt;
    }
    const off_t size = st.st_size;
    FmtChunk fmt{1, 1, 22050, 2, 16};
    std::optional<std::pair<off_t, uint32_t>> data;
    off_t off = 12;
    for (int chunk = 0; chunk < kMaxWavChunks && off + 8 <= size; ++chunk)
    {
        std::array<uint8_t, 8> head{};
        if (!ReadAt(fd, head, off))
        {
            break;
        }
        uint32_t csz = 0;
        std::memcpy(&csz, head.data() + 4, 4);
        csz = static_cast<uint32_t>(std::min<off_t>(csz, size - off - 8));
        std::array<uint8_t, 16> body{};
        if (std::memcmp(head.data(), "fmt ", 4) == 0 && csz >= 16 && ReadAt(fd, body, off + 8))
        {
            std::memcpy(&fmt.audioFormat, body.data(), 2);
            std::memcpy(&fmt.channels, body.data() + 2, 2);
            std::memcpy(&fmt.rateHz, body.data() + 4, 4);
            std::memcpy(&fmt.blockAlign, body.data() + 12, 2);
            std::memcpy(&fmt.bitsPerSample, body.data() + 14, 2);
        }
        else if (std::memcmp(head.data(), "data", 4) == 0)
        {
            data.emplace(off + 8, csz);
        }
        off += 8 + csz + (csz & 1);
    }
    if (!data)
    {
        return std::nullopt;
    }
    return FormatOf(fmt, data->first, data->second);
}

// Copies whole frames into the ring from timeline frame `frame` on, wrapping at its end.
void WriteRing(std::span<int16_t> ring, uint64_t frame, std::span<const int16_t> samples, size_t channels)
{
    const size_t start = (frame & (kMaxStreamFrames - 1)) * channels;
    const size_t first = std::min(samples.size(), size_t{kMaxStreamFrames} * channels - start);
    std::copy_n(samples.begin(), first, ring.begin() + static_cast<ptrdiff_t>(start));
    std::ranges::copy(samples.subspan(first), ring.begin());
}

// Decodes whole read units into the stream's buffer, from its next file frame, until at least `frames` were added
// (one unit may overshoot), the buffer is full, or the stream has no passes left.
void Decode(StreamVoice voice, StreamFile& f, uint32_t frames)
{
    static std::array<uint8_t, kMaxReadBytes> bytes;
    static std::array<int16_t, kMaxUnitSamples> samples;
    const size_t index = Index(voice);
    StreamBuffer& b = gStreamBuffers[index];
    if (b.complete.load(std::memory_order_relaxed))
    {
        return;
    }
    const uint64_t played = gPublished[index].frame.load(std::memory_order_acquire);
    const size_t channels = ChannelsOf(f.format.layout);
    uint64_t written = b.written.load(std::memory_order_relaxed);
    // Each pass adds at least one frame or starts the next pass, so this ends.
    for (uint32_t added = 0; added < frames;)
    {
        if (f.nextFrame >= f.format.totalFrames)
        {
            const std::optional<Plays> next = NextPass(f.plays);
            if (!next)
            {
                b.complete.store(true, std::memory_order_release);
                return;
            }
            f.plays = *next;
            f.nextFrame = 0;
        }
        const Unit unit = UnitAt(f.format, f.nextFrame);
        const uint32_t skip = f.nextFrame - unit.firstFrame;
        const uint32_t count = unit.frames - skip;
        // min: a stream faster than the output may have stepped past `written` while it ran dry.
        if (kMaxStreamFrames - (written - std::min(played, written)) < count)
        {
            return;
        }
        GTA2_ASSERT(unit.bytes <= kMaxReadBytes, "stream read unit of %u bytes past kMaxReadBytes", unit.bytes);
        if (pread(f.fd, bytes.data(), unit.bytes, unit.offset) != static_cast<ssize_t>(unit.bytes))
        {
            LOGE("Stream voice %zu: read failed at frame %u of %u, ending it", index, f.nextFrame,
                 f.format.totalFrames);
            b.complete.store(true, std::memory_order_release);
            return;
        }
        const size_t decoded = DecodeUnit(f.format, std::span{bytes}.first(unit.bytes), samples);
        GTA2_ASSERT(decoded == size_t{unit.frames} * channels, "stream unit decoded to %zu samples, expected %zu",
                    decoded, size_t{unit.frames} * channels);
        WriteRing(b.pcm, written, std::span{samples}.subspan(skip * channels, count * channels), channels);
        written += count;
        b.written.store(written, std::memory_order_release);
        f.nextFrame += count;
        added += count;
    }
}
} // namespace

uint32_t PcmView::Frames() const
{
    const size_t bytesPerSample = bits == Bits::Eight ? 1 : 2;
    return static_cast<uint32_t>(bytes.size() / (bytesPerSample * ChannelsOf(layout)));
}

Stereo Panned(int volume, int pan)
{
    const float v = std::clamp(volume, 0, 127) / 127.0f;
    const float p = std::clamp(pan, 0, 127) / 127.0f;
    return {v * std::min(1.0f, 2.0f * (1.0f - p)), v * std::min(1.0f, 2.0f * p)};
}

void StartSample(SampleVoice voice, const Sound& sound, const Mix& mix)
{
    AssertLoop(sound.pcm, sound.loopStart, sound.loopEnd);
    GTA2_ASSERT(sound.rateHz > 0, "sample started at 0 Hz");
    Push(Cmd::StartSample{voice, sound, mix});
}

void TuneSample(SampleVoice voice, std::optional<uint32_t> rateHz, const Mix& mix)
{
    Push(Cmd::TuneSample{voice, rateHz, mix});
}

void StopSample(SampleVoice voice)
{
    Push(Cmd::StopSample{voice});
}

bool OpenStream(StreamVoice voice, const char* path)
{
    const size_t index = Index(voice);
    GTA2_ASSERT(!gFiles[index].has_value(), "stream voice %zu opened twice", index);
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
    {
        return false;
    }
    const std::optional<WavFormat> format = ReadFormat(fd);
    if (!format)
    {
        close(fd);
        return false;
    }
    // The voice is empty (never loaded, or stopped and synced by CloseStream): nothing reads the buffer until the
    // LoadStream below is applied.
    StreamBuffer& b = gStreamBuffers[index];
    b.written.store(0, std::memory_order_relaxed);
    b.complete.store(false, std::memory_order_relaxed);
    StreamFile& f = gFiles[index].emplace(
        StreamFile{fd, *format, 0, 0, Plays{uint32_t{1}}, 0, StreamState{Transport::Stopped, 0}});
    Decode(voice, f, kStreamLeadFrames);
    f.seq = Push(Cmd::LoadStream{voice, format->layout, format->rateHz});
    return true;
}

void CloseStream(StreamVoice voice)
{
    const int fd = Opened(voice).fd;
    Push(Cmd::StopStream{voice});
    Sync(); // the next open refills the buffer
    close(fd);
    gFiles[Index(voice)].reset();
}

void PlayStream(StreamVoice voice, Plays plays)
{
    const StreamState now = Current(voice);
    StreamFile& f = Opened(voice);
    f.plays = plays;
    // Decoded to its end already (a short stream fits whole): more passes reopen it.
    StreamBuffer& b = gStreamBuffers[Index(voice)];
    if (b.complete.load(std::memory_order_relaxed) && NextPass(plays))
    {
        b.complete.store(false, std::memory_order_relaxed);
    }
    f.seq = Push(Cmd::PlayStream{voice});
    f.expected = {Transport::Playing, now.frame};
}

void TuneStream(StreamVoice voice, std::optional<uint32_t> rateHz, float volume)
{
    Push(Cmd::TuneStream{voice, rateHz, Stereo{volume, volume}});
}

void SeekStream(StreamVoice voice, uint32_t ms)
{
    StreamFile& f = Opened(voice);
    const size_t index = Index(voice);
    const auto target =
        static_cast<uint32_t>(std::min<uint64_t>(uint64_t{ms} * f.format.rateHz / 1000, f.format.totalFrames));
    // The buffered frames are from the old position: restart the timeline while the callback can't read it.
    WithMixer([index] {
        if (std::optional<StreamTrack>& t = gStreamTracks[index])
        {
            t->frame = 0;
        }
        gStreamBuffers[index].written.store(0, std::memory_order_relaxed);
        gStreamBuffers[index].complete.store(false, std::memory_order_relaxed);
    });
    f.baseFrame = target;
    f.nextFrame = target;
    Decode(voice, f, kStreamLeadFrames);
}

bool StreamPlaying(StreamVoice voice)
{
    return Current(voice).transport == Transport::Playing;
}

uint32_t StreamLengthMs(StreamVoice voice)
{
    const StreamFile& f = Opened(voice);
    return static_cast<uint32_t>(uint64_t{f.format.totalFrames} * 1000 / f.format.rateHz);
}

uint32_t StreamPositionMs(StreamVoice voice)
{
    const StreamFile& f = Opened(voice);
    const StreamState now = Current(voice);
    const StreamBuffer& b = gStreamBuffers[Index(voice)];
    const bool ended = b.complete.load(std::memory_order_relaxed) &&
                       now.frame >= b.written.load(std::memory_order_relaxed);
    // Every pass is the whole file, so the timeline maps onto it modulo its length.
    const uint64_t frame = ended ? f.format.totalFrames : (f.baseFrame + now.frame) % f.format.totalFrames;
    return static_cast<uint32_t>(frame * 1000 / f.format.rateHz);
}

void Sync()
{
    WithMixer([] {});
}

void Pump()
{
    for (size_t i = 0; i < kMaxStreamVoices; ++i)
    {
        if (std::optional<StreamFile>& f = gFiles[i])
        {
            Decode(StreamVoice{static_cast<uint8_t>(i)}, *f, kMaxPumpFrames);
        }
    }
    static bool logged = false;
    const auto ranDry = [](const PublishedStream& p) { return p.underruns.load(std::memory_order_relaxed) > 0; };
    if (!logged && std::ranges::any_of(gPublished, ranDry))
    {
        LOGI("A stream ran dry: the game thread fell more than kMaxStreamFrames (%u) behind", kMaxStreamFrames);
        logged = true;
    }
}
} // namespace PortAudio

extern "C" {

void gta2_audio_init()
{
    using namespace PortAudio;
    if (gOutStream) return;
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder) return;

    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    // Six channels are taken as 5.1; the game usage lets the system spatialize them for headphones.
    AAudioStreamBuilder_setChannelCount(builder, gOutChannels);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_SONIFICATION);
    // The device's own rate (none requested) and normal buffers: callbacks every 10-20 ms rather than every couple,
    // still well inside one 33 ms game step.
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
    AAudioStreamBuilder_setDataCallback(builder, AudioCallback, nullptr);

    aaudio_result_t res = AAudioStreamBuilder_openStream(builder, &gOutStream);
    AAudioStreamBuilder_delete(builder);
    if (res == AAUDIO_OK && gOutStream)
    {
        gOutRate.store(AAudioStream_getSampleRate(gOutStream), std::memory_order_relaxed);
        AAudioStream_requestStart(gOutStream);
        LOGI("AAudio mixer started at %d Hz, %d channels, %d frames a burst", gOutRate.load(), gOutChannels,
             AAudioStream_getFramesPerBurst(gOutStream));
    }
    else
    {
        LOGE("AAudio openStream failed: %d", res);
        gOutStream = nullptr;
    }
}

void gta2_audio_shutdown()
{
    using namespace PortAudio;
    if (gOutStream)
    {
        AAudioStream_requestStop(gOutStream);
        AAudioStream_close(gOutStream);
        gOutStream = nullptr;
    }
}

void gta2_audio_set_paused(int paused)
{
    using namespace PortAudio;
    if (paused)
    {
        if (gOutStream)
        {
            AAudioStream_requestPause(gOutStream);
        }
        return;
    }
    if (gOutStream)
    {
        aaudio_stream_state_t st = AAudioStream_getState(gOutStream);
        if (st == AAUDIO_STREAM_STATE_DISCONNECTED ||
            st == AAUDIO_STREAM_STATE_CLOSED ||
            st == AAUDIO_STREAM_STATE_CLOSING ||
            st == AAUDIO_STREAM_STATE_UNKNOWN)
        {
            AAudioStream_close(gOutStream);
            gOutStream = nullptr;
        }
        else
        {
            aaudio_result_t r = AAudioStream_requestStart(gOutStream);
            if (r == AAUDIO_OK)
            {
                return;
            }
            AAudioStream_close(gOutStream);
            gOutStream = nullptr;
        }
    }
    gta2_audio_init();
}

void gta2_audio_set_master_volume(int volume)
{
    PortAudio::gMasterVol.store(std::clamp(volume, 0, 127) / 127.0f, std::memory_order_relaxed);
}

void gta2_audio_set_output_channels(int channels)
{
    using namespace PortAudio;
    const int wanted = channels == static_cast<int>(kMaxOutChannels) ? static_cast<int>(kMaxOutChannels) : 2;
    if (wanted == gOutChannels)
    {
        return;
    }
    const bool wasOpen = gOutStream != nullptr;
    if (wasOpen)
    {
        AAudioStream_requestStop(gOutStream);
        AAudioStream_close(gOutStream);
        gOutStream = nullptr;
    }
    gOutChannels = wanted;
    if (wasOpen)
    {
        gta2_audio_init(); // what was playing carries on in the new layout
    }
}

int gta2_audio_output_channels()
{
    return PortAudio::gOutChannels;
}

} // extern "C"
