// The AAudio mixer. Voices live in a fixed pool owned by the audio thread; the game thread sends them commands
// through a lock-free ring. Sample PCM is borrowed from the game's sound bank; stream PCM is decoded by the game
// thread, a chunk at a time, into a fixed ring per stream voice.
#pragma once
#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <variant>

extern "C" {
void gta2_audio_init();
void gta2_audio_shutdown();
void gta2_audio_set_paused(int paused);
void gta2_audio_set_master_volume(int volume);
// Output layout: 2 (stereo) or 6 (5.1: FL, FR, FC, LFE, BL, BR). Reopens the stream when it changes.
void gta2_audio_set_output_channels(int channels);
int gta2_audio_output_channels();
}

namespace PortAudio
{
// Everything below is called on the game thread.

inline constexpr size_t kGameChannels = 16;
inline constexpr size_t kGame3dChannels = 16;
// cSampleManager's channels, its 3D channels and its one front-end sample.
inline constexpr size_t kMaxSampleVoices = kGameChannels + kGame3dChannels + 1;
// cSampleManager's two streams: music or radio, and speech.
inline constexpr size_t kMaxStreamVoices = 2;
inline constexpr size_t kMaxOutChannels = 6;

enum class SampleVoice : uint8_t
{
};
enum class StreamVoice : uint8_t
{
};

// Volume 0..1 per side.
struct Stereo
{
    float left;
    float right;
};
// A sound placed around the listener (3D): its mono downmix reaches each output speaker (FL, FR, FC, LFE, BL, BR)
// at these gains, volume included; only the first gta2_audio_output_channels() are heard.
using SpeakerGains = std::array<float, kMaxOutChannels>;
using Mix = std::variant<Stereo, SpeakerGains>;

// Miles volume 0..127 and pan 0 (left) .. 64 (centre) .. 127 (right).
Stereo Panned(int volume, int pan);

// Sizes and offsets of PCM data.
struct Bytes
{
    uint32_t n;
    constexpr auto operator<=>(const Bytes&) const = default;
};
// Positions and lengths in PCM: a frame is one sample of each channel.
struct Frames
{
    uint32_t n;
    constexpr auto operator<=>(const Frames&) const = default;
};
struct Ms
{
    uint32_t n;
    constexpr auto operator<=>(const Ms&) const = default;
};

enum class Bits : uint8_t
{
    Eight, // unsigned
    Sixteen,
};
enum class Layout : uint8_t
{
    Mono,
    Stereo, // interleaved left, right
};

constexpr uint32_t ChannelsOf(Layout layout)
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

constexpr uint32_t BytesPerSample(Bits bits)
{
    switch (bits)
    {
    case Bits::Eight:
        return 1;
    case Bits::Sixteen:
        return 2;
    }
    std::unreachable();
}

constexpr uint32_t BytesPerFrame(Bits bits, Layout layout)
{
    return BytesPerSample(bits) * ChannelsOf(layout);
}

// The whole frames in `bytes`: a partial frame at the end is dropped.
constexpr Frames FramesIn(Bytes bytes, uint32_t bytesPerFrame)
{
    return {bytes.n / bytesPerFrame};
}

constexpr Bytes BytesOf(Frames frames, uint32_t bytesPerFrame)
{
    return {frames.n * bytesPerFrame};
}

// The frame played `ms` into a sound at rateHz (> 0); saturates at the largest frame.
constexpr Frames FramesAt(Ms ms, uint32_t rateHz)
{
    return {static_cast<uint32_t>(std::min<uint64_t>(uint64_t{ms.n} * rateHz / 1000, UINT32_MAX))};
}

// When `frames` have played at rateHz (> 0), rounded down; saturates at the largest time.
constexpr Ms MsAt(Frames frames, uint32_t rateHz)
{
    return {static_cast<uint32_t>(std::min<uint64_t>(uint64_t{frames.n} * 1000 / rateHz, UINT32_MAX))};
}

static_assert(FramesIn(Bytes{7}, 2) == Frames{3});
static_assert(FramesAt(Ms{1500}, 22050) == Frames{33075});
static_assert(MsAt(Frames{33075}, 22050) == Ms{1500});
static_assert(FramesAt(Ms{UINT32_MAX}, 48000) == Frames{UINT32_MAX});

// PCM the mixer reads in place; its owner keeps it alive and unchanged until the voice playing it is stopped and
// Sync() has returned.
struct PcmView
{
    std::span<const uint8_t> bytes;
    Bits bits;
    Layout layout;

    [[nodiscard]] constexpr Frames Length() const
    {
        return FramesIn(Bytes{static_cast<uint32_t>(bytes.size())}, BytesPerFrame(bits, layout));
    }
};

// After its first pass a looping sound replays frames [start, end): start < end <= its PCM's length.
struct Loop
{
    Frames start;
    Frames end;
};

// How many times a sound plays through.
struct Forever
{
};
using Plays = std::variant<Forever, uint32_t>;

struct Sound
{
    PcmView pcm;
    uint32_t rateHz;
    Plays plays;
    Loop loop;
};

void StartSample(SampleVoice voice, const Sound& sound, const Mix& mix);
// Rate unchanged when nullopt.
void TuneSample(SampleVoice voice, std::optional<uint32_t> rateHz, const Mix& mix);
void StopSample(SampleVoice voice);

// Opens a mono or stereo WAV file (8- or 16-bit PCM, or IMA ADPCM) on a closed stream voice, stopped at its start,
// with its first chunk decoded; false (and a log line) when it can't be read or played. Allocates nothing.
[[nodiscard]] bool OpenStream(StreamVoice voice, const char* path);
void CloseStream(StreamVoice voice);
void PlayStream(StreamVoice voice, Plays plays);
void TuneStream(StreamVoice voice, std::optional<uint32_t> rateHz, float volume);
// Waits for the mixing pass in progress (see Sync), then decodes from the new position (the end, if past it).
void SeekStream(StreamVoice voice, Ms position);
[[nodiscard]] bool StreamPlaying(StreamVoice voice);
[[nodiscard]] Ms StreamLength(StreamVoice voice);
[[nodiscard]] Ms StreamPosition(StreamVoice voice);

// Returns once the mixer has applied every command sent so far and is not mixing: PCM of voices stopped before the
// call is no longer read. Waits at most for the mixing pass in progress.
void Sync();

// Once per refresh: decodes the open streams ahead of playback, a bounded chunk each.
void Pump();
} // namespace PortAudio
