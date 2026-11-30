// Native Android AAudio mixer for GTA2 (SFX samples + PCM / IMA ADPCM WAV streams).
#include "sound/audio.h"
#include "sound/sound.h"
#include "common/overloaded.h"
#include "sound/wav.h"
#include "common/alloc_check.h"
#include "common/gta2_assert.h"
#include "common/spsc_ring.h"

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <cstdint>
#include <array>
#include <cstddef>
#include <expected>
#include <fcntl.h>
#include <optional>
#include <span>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>
#include <utility>
#include <variant>

// NOLINTBEGIN(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg): a template would lose -Wformat
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_AUDIO", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_AUDIO", __VA_ARGS__)
// NOLINTEND(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg)

namespace PortAudio
{
namespace
{
// Frames mixed per pass; a callback asking for more is mixed in several passes.
constexpr int kMixFrames = 2048;
// A logic step sends about 100 (volume, pan, rate and place for each channel); a refresh runs a few steps, whose
// commands wait in the ring until the next refresh publishes them.
constexpr size_t kMaxAudioCommands = 1024;
// Decoded frames buffered per stream voice: about 3 s at 22.05 kHz, so music outlasts a long game-thread stall.
constexpr uint32_t kMaxStreamFrames = 65536;
static_assert((kMaxStreamFrames & (kMaxStreamFrames - 1)) == 0, "the ring slot is the frame & (capacity - 1)");
// Frames decoded on opening or seeking a stream, before the next refresh tops it up.
constexpr Frames kStreamLeadFrames{8192};
// Frames decoded per stream per refresh: more than a stream plays in a 30 Hz refresh at 2x speed and 48 kHz.
constexpr Frames kMaxPumpFrames{4096};
static_assert(Wav::kMaxUnitSamples <= kMaxStreamFrames, "a whole unit fits in an empty stream buffer");

enum class Transport : uint8_t
{
    Stopped,
    Playing,
};

// Where a voice is in its PCM.
struct VoiceCursor
{
    double frame; // fractional: stepped by rateHz / the output's rate
    uint32_t rateHz;
};

// What the audio thread plays on a sample voice.
struct SampleTrack
{
    PcmView pcm{};
    LoopCount plays;
    Loop loop{};
    Mix mix;
    VoiceCursor cursor{};
    Transport transport{};
};

// What the audio thread plays on a stream voice: its StreamBuffer, from the cursor on.
struct StreamTrack
{
    Layout layout{};
    StereoGains gains;
    VoiceCursor cursor{}; // on the stream's timeline
    Transport transport{};
};

// Commands from the game thread to the audio thread.
namespace Cmd
{
struct StartSample
{
    SampleVoice voice{};
    Sound sound{};
    Mix mix;
};
struct TuneSample
{
    SampleVoice voice{};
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
    StreamVoice voice{};
    std::optional<uint32_t> rateHz;
    StereoGains gains;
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
    std::array<int16_t, size_t{kMaxStreamFrames} * 2> pcm{}; // interleaved by layout
    std::atomic<uint64_t> written{0};                        // stored after the frames it covers
    std::atomic<bool> complete{false};                       // no frame past `written` will come; stored after it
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

std::atomic<float> gMasterVol{1.0F};
AAudioStream* gOutStream = nullptr;
// The open stream's rate, the device's own (asking for another puts a resampler and the slow path in between).
// Until the stream opens and reports the device's rate.
constexpr int kDefaultOutRate = 48000;
std::atomic<int> gOutRate{kDefaultOutRate};
OutputLayout gOutLayout = OutputLayout::Stereo; // of the open stream; set before it opens (SetOutputLayout)

// Game thread only.
struct StreamFile
{
    int fd{};
    Wav::Info info{};
    Frames baseFrame{}; // the file frame at timeline frame 0
    Frames nextFrame{}; // the file frame decoded next
    LoopCount plays;    // passes left, the one being decoded included
    // The stream as the game thread last left it, until the audio thread has applied command `seq`.
    uint64_t seq{};
    StreamState expected{};
};
std::array<std::optional<StreamFile>, kMaxStreamVoices> gFiles;
uint64_t gPushed = 0;

auto Index(SampleVoice v) -> size_t
{
    const size_t index = std::to_underlying(v);
    GTA2_ASSERT(index < kMaxSampleVoices, "sample voice %zu past kMaxSampleVoices", index);
    return index;
}

auto Index(StreamVoice v) -> size_t
{
    const size_t index = std::to_underlying(v);
    GTA2_ASSERT(index < kMaxStreamVoices, "stream voice %zu past kMaxStreamVoices", index);
    return index;
}

constexpr float kPcm16Scale = 1.0F / 32768.0F;

// One PCM frame, a mono one heard on both sides.
struct StereoFrame
{
    float left;
    float right;
};

// The output the mixer writes: interleaved frames of ChannelsOf(layout) floats at rateHz.
struct MixFormat
{
    OutputLayout layout;
    double rateHz;
};

// The largest 16-bit sample, what a full-scale float mix maps to.
constexpr float kPcm16Max = 32767.0F;

template <Bits B>
auto SampleAt(std::span<const uint8_t> bytes, size_t i) -> float
{
    if constexpr (B == Bits::Eight)
    {
        return static_cast<float>(Wav::Pcm16Of(bytes[i])) * kPcm16Scale;
    }
    else
    {
        int16_t v = 0;
        std::memcpy(&v, bytes.subspan(i * sizeof(v), sizeof(v)).data(), sizeof(v)); // bank offsets need not be even
        return static_cast<float>(v) * kPcm16Scale;
    }
}

// A sample's PCM, frames [0, end) of it playable.
template <Bits B, Layout L>
struct SamplePcm
{
    std::span<const uint8_t> bytes;
    uint64_t end{}; // <= the PCM's length

    [[nodiscard]] auto At(uint64_t frame) const -> StereoFrame
    {
        if constexpr (L == Layout::Mono)
        {
            const float v = SampleAt<B>(bytes, frame);
            return {.left = v, .right = v};
        }
        else
        {
            return {SampleAt<B>(bytes, frame * 2), SampleAt<B>(bytes, (frame * 2) + 1)};
        }
    }
};

// A stream's ring, timeline frames below `end` (and at most kMaxStreamFrames back from it) playable.
template <Layout L>
struct StreamPcm
{
    std::span<const int16_t> ring;
    uint64_t end{};

    [[nodiscard]] auto At(uint64_t frame) const -> StereoFrame
    {
        const size_t slot = (frame & (kMaxStreamFrames - 1)) * ChannelsOf(L);
        const float left = ring[slot] * kPcm16Scale;
        if constexpr (L == Layout::Mono)
        {
            return {.left = left, .right = left};
        }
        else
        {
            return {.left = left, .right = ring[slot + 1] * kPcm16Scale};
        }
    }
};

// Adds one PCM frame into one output frame.
void AddFrame(std::span<float> out, StereoFrame frame, const StereoGains& gains)
{
    out[0] += frame.left * gains.left.Value();
    out[1] += frame.right * gains.right.Value();
}

void AddFrame(std::span<float> out, StereoFrame frame, const SpeakerGains& gains)
{
    const float mono = 0.5F * (frame.left + frame.right);
    std::ranges::transform(out, gains, out.begin(),
                           [mono](float mixed, UnitGain g) { return mixed + (mono * g.Value()); });
}

// Adds the voice's frames from its cursor on into `out` (whole output frames) until `out` is full or the cursor
// reaches the end of `pcm`; returns the output frames written. The cursor moves past the frames mixed.
template <typename Pcm, typename Gains>
auto MixVoice(const Pcm& pcm, const Gains& gains, VoiceCursor& cursor, MixFormat format, std::span<float> out) -> size_t
{
    const size_t channels = ChannelsOf(format.layout);
    GTA2_ASSERT(out.size() % channels == 0, "mix span of %zu floats is not whole %zu-channel frames", out.size(),
                channels);
    const double step = cursor.rateHz / format.rateHz;
    const size_t frames = out.size() / channels;
    for (size_t i = 0; i < frames; ++i)
    {
        const auto frame = static_cast<uint64_t>(cursor.frame);
        if (frame >= pcm.end)
        {
            return i;
        }
        AddFrame(out.subspan(i * channels, channels), pcm.At(frame), gains);
        cursor.frame += step;
    }
    return frames;
}

// Mixes the sample into `out`, looping it while it has passes left.
template <Bits B, Layout L, typename Gains>
void MixSampleAs(SampleTrack& t, const Gains& gains, MixFormat format, std::span<float> out)
{
    // In range: the loop lies in the PCM, checked when the track was set.
    const SamplePcm<B, L> pcm{t.pcm.bytes, t.loop.end.n};
    const size_t channels = ChannelsOf(format.layout);
    // Each pass mixes at least one frame (asserted below), so this ends within out's frames.
    while (!out.empty())
    {
        out = out.subspan(MixVoice(pcm, gains, t.cursor, format, out) * channels);
        if (out.empty())
        {
            return;
        }
        const std::optional<LoopCount> next = NextPass(t.plays);
        if (!next)
        {
            t.transport = Transport::Stopped;
            return;
        }
        t.plays = *next;
        t.cursor.frame = t.loop.start.n;
        GTA2_ASSERT(t.loop.start < t.loop.end, "sample loop [%u, %u) is empty", t.loop.start.n, t.loop.end.n);
    }
}

template <Bits B, typename Gains>
void MixSampleBits(SampleTrack& t, const Gains& gains, MixFormat format, std::span<float> out)
{
    switch (t.pcm.layout)
    {
    case Layout::Mono:
        MixSampleAs<B, Layout::Mono>(t, gains, format, out);
        return;
    case Layout::Stereo:
        MixSampleAs<B, Layout::Stereo>(t, gains, format, out);
        return;
    }
}

void MixSample(SampleTrack& t, MixFormat format, std::span<float> out)
{
    std::visit(
        [&](const auto& gains) {
            switch (t.pcm.bits)
            {
            case Bits::Eight:
                MixSampleBits<Bits::Eight>(t, gains, format, out);
                return;
            case Bits::Sixteen:
                MixSampleBits<Bits::Sixteen>(t, gains, format, out);
                return;
            }
        },
        t.mix);
}

// Mixes the stream into `out` while its buffer has frames.
template <Layout L>
void MixStreamAs(StreamTrack& t, const StreamBuffer& b, PublishedStream& published, MixFormat format,
                 std::span<float> out)
{
    // `complete` first: once it reads true, `written` is final.
    const bool complete = b.complete.load(std::memory_order_acquire);
    const StreamPcm<L> pcm{b.pcm, b.written.load(std::memory_order_acquire)};
    if (MixVoice(pcm, t.gains, t.cursor, format, out) * ChannelsOf(format.layout) == out.size())
    {
        return;
    }
    if (complete)
    {
        t.transport = Transport::Stopped;
    }
    else
    {
        published.underruns.fetch_add(1, std::memory_order_relaxed);
    }
}

void MixStream(StreamTrack& t, const StreamBuffer& b, PublishedStream& published, MixFormat format,
               std::span<float> out)
{
    switch (t.layout)
    {
    case Layout::Mono:
        MixStreamAs<Layout::Mono>(t, b, published, format, out);
        return;
    case Layout::Stereo:
        MixStreamAs<Layout::Stereo>(t, b, published, format, out);
        return;
    }
}

void AssertLoop(const PcmView& pcm, Loop loop)
{
    GTA2_ASSERT(loop.start < loop.end && loop.end <= pcm.Length(), "loop [%u, %u) outside %u frames", loop.start.n,
                loop.end.n, pcm.Length().n);
}

void Apply(const Command& command)
{
    std::visit(Overloaded{
                   [](const Cmd::StartSample& cmd) {
                       gSampleTracks[Index(cmd.voice)] =
                           SampleTrack{.pcm = cmd.sound.pcm,
                                       .plays = cmd.sound.plays,
                                       .loop = cmd.sound.loop,
                                       .mix = cmd.mix,
                                       .cursor = VoiceCursor{.frame = 0.0, .rateHz = cmd.sound.rateHz},
                                       .transport = Transport::Playing};
                   },
                   [](const Cmd::TuneSample& cmd) {
                       if (std::optional<SampleTrack>& t = gSampleTracks[Index(cmd.voice)])
                       {
                           t->cursor.rateHz = cmd.rateHz.value_or(t->cursor.rateHz);
                           t->mix = cmd.mix;
                       }
                   },
                   [](const Cmd::StopSample& cmd) { gSampleTracks[Index(cmd.voice)].reset(); },
                   [](const Cmd::LoadStream& cmd) {
                       gStreamTracks[Index(cmd.voice)] =
                           StreamTrack{.layout = cmd.layout,
                                       .gains = Unpanned(Volume::Full()),
                                       .cursor = VoiceCursor{.frame = 0.0, .rateHz = cmd.rateHz},
                                       .transport = Transport::Stopped};
                   },
                   [](const Cmd::PlayStream& cmd) {
                       // cppcheck-suppress constVariableReference ; false positive: the track is written through ->
                       if (std::optional<StreamTrack>& t = gStreamTracks[Index(cmd.voice)])
                       {
                           t->transport = Transport::Playing;
                       }
                   },
                   [](const Cmd::TuneStream& cmd) {
                       if (std::optional<StreamTrack>& t = gStreamTracks[Index(cmd.voice)])
                       {
                           t->cursor.rateHz = cmd.rateHz.value_or(t->cursor.rateHz);
                           t->gains = cmd.gains;
                       }
                   },
                   [](const Cmd::StopStream& cmd) { gStreamTracks[Index(cmd.voice)].reset(); },
               },
               command);
}

// The caller holds gMixer. Returns how many commands were applied; the caller stores gApplied once the voices
// are published.
auto ApplyCommands() -> uint64_t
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
        gPublished[i].frame.store(t ? static_cast<uint64_t>(t->cursor.frame) : 0, std::memory_order_release);
    }
    gApplied.store(gApplied.load(std::memory_order_relaxed) + applied, std::memory_order_release);
}

// The audio thread: no allocation, no waiting.
auto AudioCallback(AAudioStream* /*unused*/, void* /*unused*/, void* audioData, int32_t numFrames)
    -> aaudio_data_callback_result_t
{
    static std::array<float, size_t{kMixFrames} * kMaxOutChannels> mix;
    const AllocCheck::Counts allocsBefore = AllocCheck::ThisThread();
    const size_t nch = ChannelsOf(gOutLayout);
    const std::span<int16_t> out(static_cast<int16_t*>(audioData), static_cast<size_t>(numFrames) * nch);
    if (gMixer.test_and_set(std::memory_order_acquire))
    {
        std::ranges::fill(out, int16_t{0});
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    const uint64_t applied = ApplyCommands();
    const MixFormat format{.layout = gOutLayout,
                           .rateHz = static_cast<double>(gOutRate.load(std::memory_order_relaxed))};
    const float master = gMasterVol.load(std::memory_order_relaxed);
    for (int done = 0; done < numFrames;)
    {
        const int frames = std::min(numFrames - done, kMixFrames);
        const std::span<float> pass = std::span{mix}.first(static_cast<size_t>(frames) * nch);
        std::ranges::fill(pass, 0.0F);
        for (std::optional<SampleTrack>& t : gSampleTracks)
        {
            if (t && t->transport == Transport::Playing)
            {
                MixSample(*t, format, pass);
            }
        }
        for (size_t i = 0; i < kMaxStreamVoices; ++i)
        {
            if (std::optional<StreamTrack>& t = gStreamTracks[i]; t && t->transport == Transport::Playing)
            {
                MixStream(*t, gStreamBuffers[i], gPublished[i], format, pass);
            }
        }
        std::ranges::transform(pass, out.subspan(static_cast<size_t>(done) * nch).begin(), [master](float v) {
            return static_cast<int16_t>(std::clamp(v * master, -1.0F, 1.0F) * kPcm16Max);
        });
        done += frames;
    }
    PublishStreams(applied);
    gMixer.clear(std::memory_order_release);
    AllocCheck::AssertNoneSince(allocsBefore, "audio callback");
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

// Runs f on the game thread while the callback is not mixing, after every published command was applied (staged
// ones wait for the next Pump or Sync); the voices are published after f. Waits at most for the mixing pass in
// progress.
template <typename F>
void WithMixer(F&& action)
{
    while (gMixer.test_and_set(std::memory_order_acquire))
    {
        std::this_thread::yield(); // the callback is mixing: at most one pass
    }
    const uint64_t applied = ApplyCommands();
    std::forward<F>(action)();
    PublishStreams(applied);
    gMixer.clear(std::memory_order_release);
}

// Stages the command for the audio thread, which sees it at the next Pump or Sync. Returns its sequence number: it
// has been applied once gApplied reaches it.
auto Push(const Command& command) -> uint64_t
{
    if (!gCommands.TryStage(command))
    {
        // Nothing drains the ring while the output is paused, closed or disconnected.
        static bool logged = false;
        if (!logged)
        {
            LOGI("Audio command ring full (%zu): applying commands on the game thread", kMaxAudioCommands);
            logged = true;
        }
        Sync();
        GTA2_ASSERT(gCommands.TryStage(command), "audio command ring full right after Sync");
    }
    return ++gPushed;
}

auto Opened(StreamVoice voice) -> StreamFile&
{
    const size_t index = Index(voice);
    std::optional<StreamFile>& file = gFiles[index];
    GTA2_ASSERT(file.has_value(), "stream voice %zu is not open", index);
    return file.value();
}

auto Current(StreamVoice voice) -> StreamState
{
    const StreamFile& file = Opened(voice);
    if (gApplied.load(std::memory_order_acquire) < file.seq)
    {
        return file.expected;
    }
    const PublishedStream& published = gPublished[Index(voice)];
    return {.transport = published.transport.load(std::memory_order_relaxed),
            .frame = published.frame.load(std::memory_order_relaxed)};
}

// The WAV's format, or nullopt (logged) when it can't be read or played. Game thread only.
auto ReadInfo(int descriptor, const char* path) -> std::optional<Wav::Info>
{
    static std::array<uint8_t, Wav::kMaxHeaderBytes> header;
    struct stat fileStat{};
    if (fstat(descriptor, &fileStat) != 0 || fileStat.st_size > off_t{UINT32_MAX})
    {
        LOGE("%s: no size, or past 4 GB", path);
        return std::nullopt;
    }
    const Bytes fileSize{static_cast<uint32_t>(fileStat.st_size)};
    const size_t wanted = std::min<size_t>(header.size(), fileSize.n);
    if (pread(descriptor, header.data(), wanted, 0) != static_cast<ssize_t>(wanted))
    {
        LOGE("%s: header read failed", path);
        return std::nullopt;
    }
    const std::expected<Wav::Info, Wav::Error> info = Wav::Parse(std::span{header}.first(wanted), fileSize);
    if (!info)
    {
        LOGE("%s: refused, %s", path, Wav::Describe(info.error()));
        return std::nullopt;
    }
    static bool loggedTruncated = false;
    if (info->dataExtent == Wav::Extent::Truncated && !loggedTruncated)
    {
        LOGI("%s: data chunk runs past the end of the file, playing the %u frames present (logged once)", path,
             info->length.n);
        loggedTruncated = true;
    }
    return *info;
}

// Copies whole frames into the ring from timeline frame `frame` on, wrapping at its end.
void WriteRing(std::span<int16_t> ring, uint64_t frame, std::span<const int16_t> samples, size_t channels)
{
    const size_t start = (frame & (kMaxStreamFrames - 1)) * channels;
    const size_t first = std::min(samples.size(), (size_t{kMaxStreamFrames} * channels) - start);
    std::copy_n(samples.begin(), first, ring.begin() + static_cast<ptrdiff_t>(start));
    std::ranges::copy(samples.subspan(first), ring.begin());
}

// Decodes whole read units into the stream's buffer, from its next file frame, until at least `frames` were added
// (one unit may overshoot), the buffer is full, or the stream has no passes left.
void Decode(StreamVoice voice, StreamFile& file, Frames frames)
{
    static std::array<uint8_t, Wav::kMaxUnitBytes> bytes;
    static std::array<int16_t, Wav::kMaxUnitSamples> samples;
    const size_t index = Index(voice);
    StreamBuffer& b = gStreamBuffers[index];
    if (b.complete.load(std::memory_order_relaxed))
    {
        return;
    }
    const uint64_t played = gPublished[index].frame.load(std::memory_order_acquire);
    const size_t channels = ChannelsOf(file.info.layout);
    uint64_t written = b.written.load(std::memory_order_relaxed);
    // Each pass adds at least one frame or starts the next pass, so this ends.
    for (uint32_t added = 0; added < frames.n;)
    {
        if (file.nextFrame >= file.info.length)
        {
            const std::optional<LoopCount> next = NextPass(file.plays);
            if (!next)
            {
                b.complete.store(true, std::memory_order_release);
                return;
            }
            file.plays = *next;
            file.nextFrame = Frames{0};
        }
        const Wav::Unit unit = Wav::UnitAt(file.info, file.nextFrame);
        const uint32_t skip = file.nextFrame.n - unit.first.n;
        const uint32_t count = unit.length.n - skip;
        // min: a stream faster than the output may have stepped past `written` while it ran dry.
        if (kMaxStreamFrames - (written - std::min(played, written)) < count)
        {
            return;
        }
        GTA2_ASSERT(unit.size.n <= Wav::kMaxUnitBytes, "stream read unit of %u bytes past kMaxUnitBytes", unit.size.n);
        if (pread(file.fd, bytes.data(), unit.size.n, off_t{unit.offset.n}) != static_cast<ssize_t>(unit.size.n))
        {
            LOGE("Stream voice %zu: read failed at frame %u of %u, ending it", index, file.nextFrame.n,
                 file.info.length.n);
            b.complete.store(true, std::memory_order_release);
            return;
        }
        const size_t decoded = Wav::Decode(file.info, std::span{bytes}.first(unit.size.n), samples);
        GTA2_ASSERT(decoded == size_t{unit.length.n} * channels, "stream unit decoded to %zu samples, expected %zu",
                    decoded, size_t{unit.length.n} * channels);
        WriteRing(b.pcm, written, std::span{samples}.subspan(skip * channels, count * channels), channels);
        written += count;
        b.written.store(written, std::memory_order_release);
        file.nextFrame = Frames{file.nextFrame.n + count};
        added += count;
    }
}
} // namespace

void StartSample(SampleVoice voice, const Sound& sound, const Mix& mix)
{
    AssertLoop(sound.pcm, sound.loop);
    GTA2_ASSERT(sound.rateHz > 0, "sample started at 0 Hz");
    Push(Cmd::StartSample{.voice = voice, .sound = sound, .mix = mix});
}

void TuneSample(SampleVoice voice, std::optional<uint32_t> rateHz, const Mix& mix)
{
    Push(Cmd::TuneSample{.voice = voice, .rateHz = rateHz, .mix = mix});
}

void StopSample(SampleVoice voice)
{
    Push(Cmd::StopSample{voice});
}

auto OpenStream(StreamVoice voice, const char* path) -> bool
{
    const size_t index = Index(voice);
    GTA2_ASSERT(!gFiles[index].has_value(), "stream voice %zu opened twice", index);
    const int descriptor = open(path, O_RDONLY | O_CLOEXEC); // NOLINT(cppcoreguidelines-pro-type-vararg): POSIX open
    if (descriptor < 0)
    {
        return false;
    }
    const std::optional<Wav::Info> info = ReadInfo(descriptor, path);
    if (!info)
    {
        close(descriptor);
        return false;
    }
    // The voice is empty (never loaded, or stopped and synced by CloseStream): nothing reads the buffer until the
    // LoadStream below is applied.
    StreamBuffer& b = gStreamBuffers[index];
    b.written.store(0, std::memory_order_relaxed);
    b.complete.store(false, std::memory_order_relaxed);
    StreamFile& file =
        gFiles[index].emplace(StreamFile{.fd = descriptor,
                                         .info = *info,
                                         .baseFrame = Frames{0},
                                         .nextFrame = Frames{0},
                                         .plays = LoopCount{Times{1}},
                                         .seq = 0,
                                         .expected = StreamState{.transport = Transport::Stopped, .frame = 0}});
    Decode(voice, file, kStreamLeadFrames);
    file.seq = Push(Cmd::LoadStream{.voice = voice, .layout = info->layout, .rateHz = info->rateHz});
    return true;
}

void CloseStream(StreamVoice voice)
{
    const int descriptor = Opened(voice).fd;
    Push(Cmd::StopStream{voice});
    Sync(); // the next open refills the buffer
    close(descriptor);
    gFiles[Index(voice)].reset();
}

void PlayStream(StreamVoice voice, LoopCount plays)
{
    const StreamState now = Current(voice);
    StreamFile& file = Opened(voice);
    file.plays = plays;
    // Decoded to its end already (a short stream fits whole): more passes reopen it.
    StreamBuffer& b = gStreamBuffers[Index(voice)];
    if (b.complete.load(std::memory_order_relaxed) && NextPass(plays))
    {
        b.complete.store(false, std::memory_order_relaxed);
    }
    file.seq = Push(Cmd::PlayStream{voice});
    file.expected = {.transport = Transport::Playing, .frame = now.frame};
}

void TuneStream(StreamVoice voice, std::optional<uint32_t> rateHz, Volume volume)
{
    Push(Cmd::TuneStream{.voice = voice, .rateHz = rateHz, .gains = Unpanned(volume)});
}

void SeekStream(StreamVoice voice, Ms position)
{
    StreamFile& file = Opened(voice);
    const size_t index = Index(voice);
    const Frames target = std::min(FramesAt(position, file.info.rateHz), file.info.length);
    // The buffered frames are from the old position: restart the timeline while the callback can't read it. Commands
    // still staged for this voice (load: timeline at 0; play; tune) stay staged, so a volume set after the seek
    // reaches the mixer with the start before it (sound_obj::HandleVocalStreamSwitching_57DF10 starts, seeks, then
    // sets the volume).
    WithMixer([index] {
        // cppcheck-suppress constVariableReference ; false positive: the track is written through ->
        if (std::optional<StreamTrack>& t = gStreamTracks[index])
        {
            t->cursor.frame = 0;
        }
        gStreamBuffers[index].written.store(0, std::memory_order_relaxed);
        gStreamBuffers[index].complete.store(false, std::memory_order_relaxed);
    });
    file.baseFrame = target;
    file.nextFrame = target;
    Decode(voice, file, kStreamLeadFrames);
}

auto StreamPlaying(StreamVoice voice) -> bool
{
    return Current(voice).transport == Transport::Playing;
}

auto StreamLength(StreamVoice voice) -> Ms
{
    const StreamFile& file = Opened(voice);
    return MsAt(file.info.length, file.info.rateHz);
}

auto StreamPosition(StreamVoice voice) -> Ms
{
    const StreamFile& file = Opened(voice);
    const StreamState now = Current(voice);
    const StreamBuffer& b = gStreamBuffers[Index(voice)];
    const bool ended =
        b.complete.load(std::memory_order_relaxed) && now.frame >= b.written.load(std::memory_order_relaxed);
    // Every pass is the whole file, so the timeline maps onto it modulo its length.
    const Frames frame =
        ended ? file.info.length : Frames{static_cast<uint32_t>((file.baseFrame.n + now.frame) % file.info.length.n)};
    return MsAt(frame, file.info.rateHz);
}

void Sync()
{
    gCommands.Publish();
    WithMixer([] {});
    GTA2_ASSERT(gApplied.load(std::memory_order_relaxed) == gPushed, "%llu of %llu audio commands applied",
                static_cast<unsigned long long>(gApplied.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(gPushed));
}

void Pump()
{
    // The game starts a sound and sets its volume in separate calls (cSampleManager::PlayVocal_58E510, then
    // SetVocalVolume_58E6D0): published per refresh, both are applied before the sound is first mixed.
    gCommands.Publish();
    for (size_t i = 0; i < kMaxStreamVoices; ++i)
    {
        if (std::optional<StreamFile>& file = gFiles[i])
        {
            Decode(StreamVoice{static_cast<uint8_t>(i)}, *file, kMaxPumpFrames);
        }
    }
    static bool logged = false;
    const auto ranDry = [](const PublishedStream& published) {
        return published.underruns.load(std::memory_order_relaxed) > 0;
    };
    if (!logged && std::ranges::any_of(gPublished, ranDry))
    {
        LOGI("A stream ran dry: the game thread fell more than kMaxStreamFrames (%u) behind", kMaxStreamFrames);
        logged = true;
    }
}

void Init()
{
    if (gOutStream != nullptr)
    {
        return;
    }
    AAudioStreamBuilder* builder = nullptr;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || (builder == nullptr))
    {
        return;
    }

    const auto channels = static_cast<int32_t>(ChannelsOf(gOutLayout));
    AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    // Six channels are taken as 5.1; the game usage lets the system spatialize them for headphones.
    AAudioStreamBuilder_setChannelCount(builder, channels);
    AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setContentType(builder, AAUDIO_CONTENT_TYPE_SONIFICATION);
    // The device's own rate (none requested) and normal buffers: callbacks every 10-20 ms rather than every couple,
    // still well inside one 33 ms game step.
    AAudioStreamBuilder_setPerformanceMode(builder, AAUDIO_PERFORMANCE_MODE_NONE);
    AAudioStreamBuilder_setDataCallback(builder, AudioCallback, nullptr);

    aaudio_result_t const res = AAudioStreamBuilder_openStream(builder, &gOutStream);
    AAudioStreamBuilder_delete(builder);
    if (res == AAUDIO_OK && (gOutStream != nullptr))
    {
        gOutRate.store(AAudioStream_getSampleRate(gOutStream), std::memory_order_relaxed);
        AAudioStream_requestStart(gOutStream);
        LOGI("AAudio mixer started at %d Hz, %d channels, %d frames a burst", gOutRate.load(), channels,
             AAudioStream_getFramesPerBurst(gOutStream));
    }
    else
    {
        LOGE("AAudio openStream failed: %d", res);
        gOutStream = nullptr;
    }
}

void Shutdown()
{
    if (gOutStream != nullptr)
    {
        AAudioStream_requestStop(gOutStream);
        AAudioStream_close(gOutStream);
        gOutStream = nullptr;
    }
}

void Pause()
{
    if (gOutStream != nullptr)
    {
        AAudioStream_requestPause(gOutStream);
    }
}

void Resume()
{
    if (gOutStream != nullptr)
    {
        aaudio_stream_state_t const state = AAudioStream_getState(gOutStream);
        if (state == AAUDIO_STREAM_STATE_DISCONNECTED || state == AAUDIO_STREAM_STATE_CLOSED ||
            state == AAUDIO_STREAM_STATE_CLOSING || state == AAUDIO_STREAM_STATE_UNKNOWN)
        {
            AAudioStream_close(gOutStream);
            gOutStream = nullptr;
        }
        else
        {
            aaudio_result_t const r = AAudioStream_requestStart(gOutStream);
            if (r == AAUDIO_OK)
            {
                return;
            }
            AAudioStream_close(gOutStream);
            gOutStream = nullptr;
        }
    }
    Init();
}

void SetMasterVolume(Volume volume)
{
    gMasterVol.store(volume.Gain(), std::memory_order_relaxed);
}

void SetOutputLayout(OutputLayout layout)
{
    if (layout == gOutLayout)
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
    gOutLayout = layout;
    if (wasOpen)
    {
        Init(); // what was playing carries on in the new layout
    }
}

auto CurrentOutputLayout() -> OutputLayout
{
    return gOutLayout;
}
} // namespace PortAudio
