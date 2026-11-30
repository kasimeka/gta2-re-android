// The AAudio mixer. Voices live in a fixed pool owned by the audio thread; the game thread sends them commands
// through a lock-free ring. Sample PCM is borrowed from the game's sound bank; stream PCM is decoded by the game
// thread, a chunk at a time, into a fixed ring per stream voice.
#pragma once
#include "common/overloaded.h"

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <variant>

namespace PortAudio
{
inline constexpr size_t kMaxOutChannels = 6;

enum class OutputLayout : uint8_t
{
    Stereo,
    Surround51, // FL, FR, FC, LFE, BL, BR
};

constexpr size_t ChannelsOf(OutputLayout layout)
{
    switch (layout)
    {
    case OutputLayout::Stereo:
        return 2;
    case OutputLayout::Surround51:
        return kMaxOutChannels;
    }
    std::unreachable();
}

// Miles volume: 0 (silent) .. 127 (full).
class Volume
{
  public:
    static constexpr int kSilent = 0;
    static constexpr int kFull = 127;

    // Values out of range clamp, as Miles does.
    static constexpr Volume Of(int miles)
    {
        return Volume{static_cast<uint8_t>(std::clamp(miles, kSilent, kFull))};
    }
    static constexpr Volume Full()
    {
        return Volume{kFull};
    }
    [[nodiscard]] constexpr int Miles() const
    {
        return mLevel;
    }
    // 0..1
    [[nodiscard]] constexpr float Gain() const
    {
        return static_cast<float>(mLevel) / kFull;
    }

  private:
    explicit constexpr Volume(uint8_t level) : mLevel(level)
    {
    }
    uint8_t mLevel;
};

// Miles pan: 0 (left) .. 64 (centre) .. 127 (right).
class Pan
{
  public:
    static constexpr int kLeft = 0;
    static constexpr int kCentre = 64;
    static constexpr int kRight = 127;

    // Values out of range clamp, as Miles does.
    static constexpr Pan Of(int miles)
    {
        return Pan{static_cast<uint8_t>(std::clamp(miles, kLeft, kRight))};
    }
    static constexpr Pan Centre()
    {
        return Pan{kCentre};
    }
    // 0 (left) .. 1 (right)
    [[nodiscard]] constexpr float Position() const
    {
        return static_cast<float>(mPosition) / kRight;
    }

  private:
    explicit constexpr Pan(uint8_t position) : mPosition(position)
    {
    }
    uint8_t mPosition;
};

// Gain 0..1 per side.
struct StereoGains
{
    float left;
    float right;
};
// A sound placed around the listener (3D): its mono downmix reaches each output speaker (FL, FR, FC, LFE, BL, BR)
// at these gains, volume included; only the first ChannelsOf(CurrentOutputLayout()) are heard.
using SpeakerGains = std::array<float, kMaxOutChannels>;
using Mix = std::variant<StereoGains, SpeakerGains>;

// Full on the panned-to side, fading out on the other past the centre.
constexpr StereoGains Panned(Volume volume, Pan pan)
{
    const float v = volume.Gain();
    const float p = pan.Position();
    return {v * std::min(1.0f, 2.0f * (1.0f - p)), v * std::min(1.0f, 2.0f * p)};
}
static_assert(Panned(Volume::Full(), Pan::Of(Pan::kLeft)).left == 1.0f);
static_assert(Panned(Volume::Full(), Pan::Of(Pan::kLeft)).right == 0.0f);
static_assert(Panned(Volume::Full(), Pan::Centre()).right == 1.0f);
static_assert(Panned(Volume::Of(Volume::kSilent), Pan::Centre()).left == 0.0f);

// The output stream. Init, Shutdown, Pause and Resume run on the game thread.
void Init();
void Shutdown();
void Pause();
// Restarts the output, reopening it when the device dropped it.
void Resume();
void SetMasterVolume(Volume volume);
// Reopens the output when the layout changes; what was playing carries on.
void SetOutputLayout(OutputLayout layout);
[[nodiscard]] OutputLayout CurrentOutputLayout();

// Everything below is called on the game thread.

inline constexpr size_t kGameChannels = 16;
inline constexpr size_t kGame3dChannels = 16;
// cSampleManager's channels, its 3D channels and its one front-end sample.
inline constexpr size_t kMaxSampleVoices = kGameChannels + kGame3dChannels + 1;
// cSampleManager's two streams: music or radio, and speech.
inline constexpr size_t kMaxStreamVoices = 2;

enum class SampleVoice : uint8_t
{
};
enum class StreamVoice : uint8_t
{
};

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
// At least once.
class Times
{
  public:
    explicit constexpr Times(uint32_t n) : mN(std::max(n, uint32_t{1}))
    {
    }
    [[nodiscard]] constexpr uint32_t N() const
    {
        return mN;
    }

  private:
    uint32_t mN;
};
using LoopCount = std::variant<Forever, Times>;

// The passes left after the one just finished, or nullopt when that was the last.
constexpr std::optional<LoopCount> NextPass(LoopCount count)
{
    return std::visit(Overloaded{
                          [](Forever) -> std::optional<LoopCount> { return Forever{}; },
                          [](Times t) -> std::optional<LoopCount> {
                              return t.N() > 1 ? std::optional<LoopCount>{Times{t.N() - 1}} : std::nullopt;
                          },
                      },
                      count);
}
static_assert(!NextPass(Times{1}));
static_assert(std::get<Times>(*NextPass(Times{3})).N() == 2);
static_assert(std::holds_alternative<Forever>(*NextPass(Forever{})));

struct Sound
{
    PcmView pcm;
    uint32_t rateHz;
    LoopCount plays;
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
void PlayStream(StreamVoice voice, LoopCount plays);
void TuneStream(StreamVoice voice, std::optional<uint32_t> rateHz, Volume volume);
// Waits for the mixing pass in progress (see Sync), then decodes from the new position (the end, if past it).
void SeekStream(StreamVoice voice, Ms position);
[[nodiscard]] bool StreamPlaying(StreamVoice voice);
[[nodiscard]] Ms StreamLength(StreamVoice voice);
[[nodiscard]] Ms StreamPosition(StreamVoice voice);

// Returns once the mixer has applied every command sent so far and is not mixing: PCM of voices stopped before the
// call is no longer read. Waits at most for the mixing pass in progress.
void Sync();

// Once per refresh: hands the mixer every command sent since the last Pump, all applied before its next mixing pass,
// then decodes the open streams ahead of playback, a bounded chunk each.
void Pump();
} // namespace PortAudio
