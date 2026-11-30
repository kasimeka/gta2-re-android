// Native Android AAudio mixer for GTA2 (SFX samples + IMA ADPCM WAV streams).
#include "sound/audio.h"
#include "common/alloc_check.h"
#include "common/gta2_assert.h"
#include "common/spsc_ring.h"

#include <aaudio/AAudio.h>
#include <android/log.h>
#include <algorithm>
#include <atomic>
#include <bitset>
#include <cstdio>
#include <cstring>
#include <thread>
#include <utility>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_AUDIO", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_AUDIO", __VA_ARGS__)

namespace PortAudio
{
namespace
{
// Frames mixed per pass; a callback asking for more is mixed in several passes.
constexpr int kMixFrames = 2048;
// Sample voices first, then stream voices.
constexpr size_t kMaxVoices = kMaxSampleVoices + kMaxStreamVoices;
// A logic step sends about 100 (volume, pan, rate and place for each channel); the audio thread drains the ring
// every 10-20 ms.
constexpr size_t kMaxAudioCommands = 1024;

enum class VoiceId : uint8_t
{
};

VoiceId Voice(SampleVoice v)
{
    const size_t index = std::to_underlying(v);
    GTA2_ASSERT(index < kMaxSampleVoices, "sample voice %zu past kMaxSampleVoices", index);
    return VoiceId{static_cast<uint8_t>(index)};
}

VoiceId Voice(StreamVoice v)
{
    const size_t index = std::to_underlying(v);
    GTA2_ASSERT(index < kMaxStreamVoices, "stream voice %zu past kMaxStreamVoices", index);
    return VoiceId{static_cast<uint8_t>(kMaxSampleVoices + index)};
}

enum class Transport : uint8_t
{
    Stopped,
    Playing,
};

// What the audio thread plays on a voice.
struct Track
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

// Commands from the game thread to the audio thread.
struct Start
{
    VoiceId voice;
    Sound sound;
    Mix mix;
};
// A stream's PCM on its voice, stopped at its first frame.
struct Load
{
    VoiceId voice;
    PcmView pcm;
    uint32_t rateHz;
};
struct Play
{
    VoiceId voice;
    Plays plays;
};
struct Tune
{
    VoiceId voice;
    std::optional<uint32_t> rateHz;
    Mix mix;
};
struct Seek
{
    VoiceId voice;
    uint32_t frame;
};
// Empties the voice: its PCM is never read again.
struct Stop
{
    VoiceId voice;
};
using Command = std::variant<Start, Load, Play, Tune, Seek, Stop>;

// What the game thread last heard of a stream voice.
struct StreamState
{
    Transport transport;
    uint32_t frame;
};

struct PublishedStream
{
    std::atomic<Transport> transport{Transport::Stopped};
    std::atomic<uint32_t> frame{0};
};

// Owned by whoever holds gMixer: the audio callback, or the game thread inside Sync.
std::array<std::optional<Track>, kMaxVoices> gVoices;
// Set while gVoices is being mixed or changed. The callback never waits for it: if the game thread holds it, that
// callback is silent.
std::atomic_flag gMixer;
SpscRing<Command, kMaxAudioCommands> gCommands;
// Commands applied so far, stored after the voices they changed were mixed and published.
std::atomic<uint64_t> gApplied{0};
std::array<PublishedStream, kMaxStreamVoices> gPublished;

std::atomic<float> gMasterVol{1.0f};
AAudioStream* gOutStream = nullptr;
// The open stream's rate, the device's own (asking for another puts a resampler and the slow path in between).
std::atomic<int> gOutRate{48000};
int gOutChannels = 2; // of the open stream; set before it opens (gta2_audio_set_output_channels)

// Game thread only.
struct OpenedStream
{
    std::vector<int16_t> pcm; // interleaved by layout
    Layout layout;
    uint32_t sampleRate;
    // The stream as the game thread last left it, until the audio thread has applied command `seq`.
    uint64_t seq;
    StreamState expected;
};
std::array<std::optional<OpenedStream>, kMaxStreamVoices> gStreams;
std::bitset<kMaxSampleVoices> gSampleVoicesTaken;
uint64_t gPushed = 0;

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

// Adds frames [0, frames) of the track into mix (frames * nch floats), advancing it.
template <Bits B, Layout L, typename Gains>
void MixFrames(Track& t, const Gains& gains, float* mix, int frames, int nch, double step)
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
        float* out = mix + static_cast<ptrdiff_t>(i) * nch;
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
        t.frame += step;
    }
}

template <Bits B, typename Gains>
void MixLayout(Track& t, const Gains& gains, float* mix, int frames, int nch, double step)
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

void MixTrack(Track& t, float* mix, int frames, int nch, double outRate)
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
                   [](const Start& c) {
                       gVoices[std::to_underlying(c.voice)] =
                           Track{c.sound.pcm, c.sound.rateHz, c.sound.plays, c.sound.loopStart, c.sound.loopEnd,
                                 c.mix, 0.0, Transport::Playing};
                   },
                   [](const Load& c) {
                       gVoices[std::to_underlying(c.voice)] = Track{
                           c.pcm, c.rateHz, uint32_t{1}, 0, c.pcm.Frames(), Stereo{1.0f, 1.0f}, 0.0, Transport::Stopped};
                   },
                   [](const Play& c) {
                       if (std::optional<Track>& t = gVoices[std::to_underlying(c.voice)])
                       {
                           t->plays = c.plays;
                           t->transport = Transport::Playing;
                       }
                   },
                   [](const Tune& c) {
                       if (std::optional<Track>& t = gVoices[std::to_underlying(c.voice)])
                       {
                           t->rateHz = c.rateHz.value_or(t->rateHz);
                           t->mix = c.mix;
                       }
                   },
                   [](const Seek& c) {
                       if (std::optional<Track>& t = gVoices[std::to_underlying(c.voice)])
                       {
                           t->frame = c.frame;
                       }
                   },
                   [](const Stop& c) { gVoices[std::to_underlying(c.voice)].reset(); },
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
        const std::optional<Track>& t = gVoices[kMaxSampleVoices + i];
        gPublished[i].transport.store(t ? t->transport : Transport::Stopped, std::memory_order_relaxed);
        gPublished[i].frame.store(t ? static_cast<uint32_t>(t->frame) : 0, std::memory_order_relaxed);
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
        for (std::optional<Track>& t : gVoices)
        {
            if (t && t->transport == Transport::Playing)
            {
                MixTrack(*t, mix.data(), frames, nch, outRate);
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

OpenedStream& Opened(StreamVoice voice)
{
    const size_t index = std::to_underlying(voice);
    GTA2_ASSERT(index < kMaxStreamVoices && gStreams[index].has_value(), "stream voice %zu is not open", index);
    std::optional<OpenedStream>& s = gStreams[index];
    return *s;
}

PcmView View(const OpenedStream& s)
{
    return {{reinterpret_cast<const uint8_t*>(s.pcm.data()), s.pcm.size() * sizeof(int16_t)}, Bits::Sixteen, s.layout};
}

StreamState Current(StreamVoice voice)
{
    const OpenedStream& s = Opened(voice);
    if (gApplied.load(std::memory_order_acquire) < s.seq)
    {
        return s.expected;
    }
    const PublishedStream& p = gPublished[std::to_underlying(voice)];
    return {p.transport.load(std::memory_order_relaxed), p.frame.load(std::memory_order_relaxed)};
}

// IMA ADPCM tables
const int kImaIndexTable[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
const int kImaStepTable[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

inline int16_t ImaStep(uint8_t nibble, int& predictor, int& stepIdx)
{
    int step = kImaStepTable[stepIdx];
    int diff = step >> 3;
    if (nibble & 1) diff += step >> 2;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 4) diff += step;
    if (nibble & 8)
        predictor -= diff;
    else
        predictor += diff;
    predictor = std::clamp(predictor, -32768, 32767);
    stepIdx = std::clamp(stepIdx + kImaIndexTable[nibble & 0xF], 0, 88);
    return static_cast<int16_t>(predictor);
}

struct DecodedWav
{
    std::vector<int16_t> pcm;
    Layout layout;
    uint32_t sampleRate;
};

std::optional<DecodedWav> LoadWavFile(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return std::nullopt;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 44)
    {
        fclose(f);
        return std::nullopt;
    }
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    fread(buf.data(), 1, buf.size(), f);
    fclose(f);

    if (memcmp(buf.data(), "RIFF", 4) != 0 || memcmp(buf.data() + 8, "WAVE", 4) != 0)
    {
        return std::nullopt;
    }

    uint16_t audioFmt = 1, channels = 1, blockAlign = 2, bitsPerSample = 16;
    uint32_t sampleRate = 22050;
    const uint8_t* dataPtr = nullptr;
    uint32_t dataSize = 0;

    size_t off = 12;
    while (off + 8 <= buf.size())
    {
        uint32_t csz = 0;
        memcpy(&csz, buf.data() + off + 4, 4);
        if (off + 8 + csz > buf.size()) csz = static_cast<uint32_t>(buf.size() - off - 8);
        if (memcmp(buf.data() + off, "fmt ", 4) == 0 && csz >= 16)
        {
            memcpy(&audioFmt, buf.data() + off + 8, 2);
            memcpy(&channels, buf.data() + off + 10, 2);
            memcpy(&sampleRate, buf.data() + off + 12, 4);
            memcpy(&blockAlign, buf.data() + off + 20, 2);
            memcpy(&bitsPerSample, buf.data() + off + 22, 2);
        }
        else if (memcmp(buf.data() + off, "data", 4) == 0)
        {
            dataPtr = buf.data() + off + 8;
            dataSize = csz;
        }
        off += 8 + csz + (csz & 1);
    }

    if (!dataPtr || dataSize == 0 || channels == 0 || channels > 2 || sampleRate == 0) return std::nullopt;

    DecodedWav out{{}, channels == 1 ? Layout::Mono : Layout::Stereo, sampleRate};

    if (audioFmt == 1) // PCM
    {
        if (bitsPerSample == 16)
        {
            size_t count = dataSize / 2;
            out.pcm.resize(count);
            memcpy(out.pcm.data(), dataPtr, count * 2);
        }
        else if (bitsPerSample == 8)
        {
            out.pcm.resize(dataSize);
            for (size_t i = 0; i < dataSize; ++i)
            {
                out.pcm[i] = static_cast<int16_t>((static_cast<int>(dataPtr[i]) - 128) << 8);
            }
        }
    }
    else if (audioFmt == 0x11 && blockAlign >= 4 * channels) // IMA ADPCM
    {
        const uint32_t numBlocks = dataSize / blockAlign;
        out.pcm.reserve(static_cast<size_t>(numBlocks) * blockAlign * 2);
        for (uint32_t b = 0; b < numBlocks; ++b)
        {
            const uint8_t* blk = dataPtr + static_cast<size_t>(b) * blockAlign;
            int pred[2] = {0, 0};
            int idx[2] = {0, 0};
            for (int c = 0; c < channels; ++c)
            {
                int16_t p = 0;
                memcpy(&p, blk + c * 4, 2);
                pred[c] = p;
                idx[c] = std::clamp<int>(blk[c * 4 + 2], 0, 88);
                out.pcm.push_back(static_cast<int16_t>(pred[c]));
            }
            const uint8_t* p = blk + channels * 4;
            const uint8_t* end = blk + blockAlign;
            if (channels == 1)
            {
                while (p < end)
                {
                    uint8_t byte = *p++;
                    out.pcm.push_back(ImaStep(byte & 0xF, pred[0], idx[0]));
                    out.pcm.push_back(ImaStep(byte >> 4, pred[0], idx[0]));
                }
            }
            else
            {
                while (p + 8 <= end)
                {
                    int16_t l[8], r[8];
                    for (int i = 0; i < 4; ++i)
                    {
                        uint8_t byte = p[i];
                        l[i * 2] = ImaStep(byte & 0xF, pred[0], idx[0]);
                        l[i * 2 + 1] = ImaStep(byte >> 4, pred[0], idx[0]);
                    }
                    for (int i = 0; i < 4; ++i)
                    {
                        uint8_t byte = p[4 + i];
                        r[i * 2] = ImaStep(byte & 0xF, pred[1], idx[1]);
                        r[i * 2 + 1] = ImaStep(byte >> 4, pred[1], idx[1]);
                    }
                    for (int i = 0; i < 8; ++i)
                    {
                        out.pcm.push_back(l[i]);
                        out.pcm.push_back(r[i]);
                    }
                    p += 8;
                }
            }
        }
    }
    if (out.pcm.size() < (out.layout == Layout::Mono ? 1u : 2u)) return std::nullopt; // not one whole frame
    return out;
}
} // namespace

uint32_t PcmView::Frames() const
{
    const size_t bytesPerSample = bits == Bits::Eight ? 1 : 2;
    const size_t samplesPerFrame = layout == Layout::Mono ? 1 : 2;
    return static_cast<uint32_t>(bytes.size() / (bytesPerSample * samplesPerFrame));
}

Stereo Panned(int volume, int pan)
{
    const float v = std::clamp(volume, 0, 127) / 127.0f;
    const float p = std::clamp(pan, 0, 127) / 127.0f;
    return {v * std::min(1.0f, 2.0f * (1.0f - p)), v * std::min(1.0f, 2.0f * p)};
}

SampleVoice AcquireSampleVoice()
{
    for (size_t i = 0; i < kMaxSampleVoices; ++i)
    {
        if (!gSampleVoicesTaken[i])
        {
            gSampleVoicesTaken[i] = true;
            return SampleVoice{static_cast<uint8_t>(i)};
        }
    }
    GTA2_ASSERT(false, "more sample handles than kMaxSampleVoices (%zu)", kMaxSampleVoices);
    std::unreachable();
}

void ReleaseSampleVoice(SampleVoice voice)
{
    Push(Stop{Voice(voice)});
    GTA2_ASSERT(gSampleVoicesTaken[std::to_underlying(voice)], "sample voice %u released twice",
                std::to_underlying(voice));
    gSampleVoicesTaken[std::to_underlying(voice)] = false;
}

void StartSample(SampleVoice voice, const Sound& sound, const Mix& mix)
{
    AssertLoop(sound.pcm, sound.loopStart, sound.loopEnd);
    GTA2_ASSERT(sound.rateHz > 0, "sample started at 0 Hz");
    Push(Start{Voice(voice), sound, mix});
}

void TuneSample(SampleVoice voice, std::optional<uint32_t> rateHz, const Mix& mix)
{
    Push(Tune{Voice(voice), rateHz, mix});
}

void StopSample(SampleVoice voice)
{
    Push(Stop{Voice(voice)});
}

std::optional<StreamVoice> OpenStream(const char* path)
{
    const auto free = std::find_if(gStreams.begin(), gStreams.end(), [](const auto& s) { return !s.has_value(); });
    GTA2_ASSERT(free != gStreams.end(), "more streams open than kMaxStreamVoices (%zu)", kMaxStreamVoices);
    std::optional<DecodedWav> wav = LoadWavFile(path);
    if (!wav)
    {
        return std::nullopt;
    }
    const StreamVoice voice{static_cast<uint8_t>(free - gStreams.begin())};
    OpenedStream& s = free->emplace(OpenedStream{std::move(wav->pcm), wav->layout, wav->sampleRate, 0,
                                                 StreamState{Transport::Stopped, 0}});
    AssertLoop(View(s), 0, View(s).Frames());
    s.seq = Push(Load{Voice(voice), View(s), s.sampleRate});
    return voice;
}

void CloseStream(StreamVoice voice)
{
    Push(Stop{Voice(voice)});
    Sync(); // the PCM is freed next
    gStreams[std::to_underlying(voice)].reset();
}

void PlayStream(StreamVoice voice, Plays plays)
{
    const StreamState now = Current(voice);
    OpenedStream& s = Opened(voice);
    s.seq = Push(Play{Voice(voice), plays});
    s.expected = {Transport::Playing, now.frame};
}

void TuneStream(StreamVoice voice, std::optional<uint32_t> rateHz, float volume)
{
    Push(Tune{Voice(voice), rateHz, Stereo{volume, volume}});
}

void SeekStream(StreamVoice voice, uint32_t ms)
{
    const StreamState now = Current(voice);
    OpenedStream& s = Opened(voice);
    const auto frame = static_cast<uint32_t>(uint64_t{ms} * s.sampleRate / 1000);
    s.seq = Push(Seek{Voice(voice), frame});
    s.expected = {now.transport, frame};
}

bool StreamPlaying(StreamVoice voice)
{
    return Current(voice).transport == Transport::Playing;
}

uint32_t StreamLengthMs(StreamVoice voice)
{
    const OpenedStream& s = Opened(voice);
    return static_cast<uint32_t>(uint64_t{View(s).Frames()} * 1000 / s.sampleRate);
}

uint32_t StreamPositionMs(StreamVoice voice)
{
    return static_cast<uint32_t>(uint64_t{Current(voice).frame} * 1000 / Opened(voice).sampleRate);
}

void Sync()
{
    while (gMixer.test_and_set(std::memory_order_acquire))
    {
        std::this_thread::yield(); // the callback is mixing: at most one pass
    }
    PublishStreams(ApplyCommands());
    GTA2_ASSERT(gApplied.load(std::memory_order_relaxed) == gPushed, "%llu of %llu audio commands applied after Sync",
                static_cast<unsigned long long>(gApplied.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(gPushed));
    gMixer.clear(std::memory_order_release);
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
