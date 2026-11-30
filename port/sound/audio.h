// The AAudio mixer. Voices live in a fixed pool owned by the audio thread; the game thread sends them commands
// through a lock-free ring. Sample PCM is borrowed from the game's sound bank; stream PCM is decoded by the game
// thread, a chunk at a time, into a fixed ring per stream voice.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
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

// PCM the mixer reads in place; its owner keeps it alive and unchanged until the voice playing it is stopped and
// Sync() has returned.
struct PcmView
{
    std::span<const uint8_t> bytes;
    Bits bits;
    Layout layout;

    [[nodiscard]] uint32_t Frames() const;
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
    // Frames; after its first pass a looping sound replays [loopStart, loopEnd).
    uint32_t loopStart;
    uint32_t loopEnd;
};

void StartSample(SampleVoice voice, const Sound& sound, const Mix& mix);
// Rate unchanged when nullopt.
void TuneSample(SampleVoice voice, std::optional<uint32_t> rateHz, const Mix& mix);
void StopSample(SampleVoice voice);

// Opens a WAV file (PCM or IMA ADPCM) on a closed stream voice, stopped at its start, with its first chunk decoded;
// false when it can't be read. Allocates nothing.
[[nodiscard]] bool OpenStream(StreamVoice voice, const char* path);
void CloseStream(StreamVoice voice);
void PlayStream(StreamVoice voice, Plays plays);
void TuneStream(StreamVoice voice, std::optional<uint32_t> rateHz, float volume);
// Waits for the mixing pass in progress (see Sync), then decodes from the new position.
void SeekStream(StreamVoice voice, uint32_t ms);
[[nodiscard]] bool StreamPlaying(StreamVoice voice);
[[nodiscard]] uint32_t StreamLengthMs(StreamVoice voice);
[[nodiscard]] uint32_t StreamPositionMs(StreamVoice voice);

// Returns once the mixer has applied every command sent so far and is not mixing: PCM of voices stopped before the
// call is no longer read. Waits at most for the mixing pass in progress.
void Sync();

// Once per refresh: decodes the open streams ahead of playback, a bounded chunk each.
void Pump();
} // namespace PortAudio
