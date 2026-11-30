// Native Android AAudio mixer for GTA2 (SFX samples + PCM / IMA ADPCM WAV streams).
#include "sound/audio.h"
#include "sound/wav.h"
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
constexpr Frames kStreamLeadFrames{8192};
// Frames decoded per stream per refresh: more than a stream plays in a 30 Hz refresh at 2x speed and 48 kHz.
constexpr Frames kMaxPumpFrames{4096};
static_assert(Wav::kMaxUnitSamples <= kMaxStreamFrames, "a whole unit fits in an empty stream buffer");

enum class Transport : uint8_t
{
    Stopped,
    Playing,
};

// What the audio thread plays on a sample voice.
struct SampleTrack
{
    PcmView pcm;
    uint32_t rateHz;
    Plays plays;
    Loop loop;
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

// Game thread only.
struct StreamFile
{
    int fd;
    Wav::Info info;
    Frames baseFrame; // the file frame at timeline frame 0
    Frames nextFrame; // the file frame decoded next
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
        return Wav::Pcm16Of(bytes[i]) * (1.0f / 32768.0f);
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
        if (static_cast<uint32_t>(t.frame) >= t.loop.end.n)
        {
            const std::optional<Plays> next = NextPass(t.plays);
            if (!next)
            {
                t.transport = Transport::Stopped;
                return;
            }
            t.plays = *next;
            t.frame = t.loop.start.n;
        }
        // In range: the loop lies in the PCM, checked when the track was set.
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

void AssertLoop(const PcmView& pcm, Loop loop)
{
    GTA2_ASSERT(loop.start < loop.end && loop.end <= pcm.Length(), "loop [%u, %u) outside %u frames", loop.start.n,
                loop.end.n, pcm.Length().n);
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
                       gSampleTracks[Index(c.voice)] = SampleTrack{
                           c.sound.pcm, c.sound.rateHz, c.sound.plays, c.sound.loop, c.mix, 0.0, Transport::Playing};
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

// The WAV's format, or nullopt (logged) when it can't be read or played. Game thread only.
std::optional<Wav::Info> ReadInfo(int fd, const char* path)
{
    static std::array<uint8_t, Wav::kMaxHeaderBytes> header;
    struct stat st{};
    if (fstat(fd, &st) != 0 || st.st_size > off_t{UINT32_MAX})
    {
        LOGE("%s: no size, or past 4 GB", path);
        return std::nullopt;
    }
    const Bytes fileSize{static_cast<uint32_t>(st.st_size)};
    const size_t wanted = std::min<size_t>(header.size(), fileSize.n);
    if (pread(fd, header.data(), wanted, 0) != static_cast<ssize_t>(wanted))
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
    const size_t first = std::min(samples.size(), size_t{kMaxStreamFrames} * channels - start);
    std::copy_n(samples.begin(), first, ring.begin() + static_cast<ptrdiff_t>(start));
    std::ranges::copy(samples.subspan(first), ring.begin());
}

// Decodes whole read units into the stream's buffer, from its next file frame, until at least `frames` were added
// (one unit may overshoot), the buffer is full, or the stream has no passes left.
void Decode(StreamVoice voice, StreamFile& f, Frames frames)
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
    const size_t channels = ChannelsOf(f.info.layout);
    uint64_t written = b.written.load(std::memory_order_relaxed);
    // Each pass adds at least one frame or starts the next pass, so this ends.
    for (uint32_t added = 0; added < frames.n;)
    {
        if (f.nextFrame >= f.info.length)
        {
            const std::optional<Plays> next = NextPass(f.plays);
            if (!next)
            {
                b.complete.store(true, std::memory_order_release);
                return;
            }
            f.plays = *next;
            f.nextFrame = Frames{0};
        }
        const Wav::Unit unit = Wav::UnitAt(f.info, f.nextFrame);
        const uint32_t skip = f.nextFrame.n - unit.first.n;
        const uint32_t count = unit.length.n - skip;
        // min: a stream faster than the output may have stepped past `written` while it ran dry.
        if (kMaxStreamFrames - (written - std::min(played, written)) < count)
        {
            return;
        }
        GTA2_ASSERT(unit.size.n <= Wav::kMaxUnitBytes, "stream read unit of %u bytes past kMaxUnitBytes",
                    unit.size.n);
        if (pread(f.fd, bytes.data(), unit.size.n, off_t{unit.offset.n}) != static_cast<ssize_t>(unit.size.n))
        {
            LOGE("Stream voice %zu: read failed at frame %u of %u, ending it", index, f.nextFrame.n,
                 f.info.length.n);
            b.complete.store(true, std::memory_order_release);
            return;
        }
        const size_t decoded = Wav::Decode(f.info, std::span{bytes}.first(unit.size.n), samples);
        GTA2_ASSERT(decoded == size_t{unit.length.n} * channels, "stream unit decoded to %zu samples, expected %zu",
                    decoded, size_t{unit.length.n} * channels);
        WriteRing(b.pcm, written, std::span{samples}.subspan(skip * channels, count * channels), channels);
        written += count;
        b.written.store(written, std::memory_order_release);
        f.nextFrame = Frames{f.nextFrame.n + count};
        added += count;
    }
}
} // namespace

Stereo Panned(int volume, int pan)
{
    const float v = std::clamp(volume, 0, 127) / 127.0f;
    const float p = std::clamp(pan, 0, 127) / 127.0f;
    return {v * std::min(1.0f, 2.0f * (1.0f - p)), v * std::min(1.0f, 2.0f * p)};
}

void StartSample(SampleVoice voice, const Sound& sound, const Mix& mix)
{
    AssertLoop(sound.pcm, sound.loop);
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
    const std::optional<Wav::Info> info = ReadInfo(fd, path);
    if (!info)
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
        StreamFile{fd, *info, Frames{0}, Frames{0}, Plays{uint32_t{1}}, 0, StreamState{Transport::Stopped, 0}});
    Decode(voice, f, kStreamLeadFrames);
    f.seq = Push(Cmd::LoadStream{voice, info->layout, info->rateHz});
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

void SeekStream(StreamVoice voice, Ms position)
{
    StreamFile& f = Opened(voice);
    const size_t index = Index(voice);
    const Frames target = std::min(FramesAt(position, f.info.rateHz), f.info.length);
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

Ms StreamLength(StreamVoice voice)
{
    const StreamFile& f = Opened(voice);
    return MsAt(f.info.length, f.info.rateHz);
}

Ms StreamPosition(StreamVoice voice)
{
    const StreamFile& f = Opened(voice);
    const StreamState now = Current(voice);
    const StreamBuffer& b = gStreamBuffers[Index(voice)];
    const bool ended = b.complete.load(std::memory_order_relaxed) &&
                       now.frame >= b.written.load(std::memory_order_relaxed);
    // Every pass is the whole file, so the timeline maps onto it modulo its length.
    const Frames frame =
        ended ? f.info.length : Frames{static_cast<uint32_t>((f.baseFrame.n + now.frame) % f.info.length.n)};
    return MsAt(frame, f.info.rateHz);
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
