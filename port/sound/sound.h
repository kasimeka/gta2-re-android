// The sound slice's facade: the AAudio output's lifecycle and settings, and the 3D placement the sound3d slice
// provides for the game's 3D sounds.
#pragma once
#include <jni.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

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

    // Values out of range clamp, as Miles does. Long: Miles' S32 is long on LP64.
    static constexpr Volume Of(long miles)
    {
        return Volume{static_cast<uint8_t>(std::clamp<long>(miles, kSilent, kFull))};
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

// A sound placed around the listener (3D): its mono downmix reaches each output speaker (FL, FR, FC, LFE, BL, BR)
// at these gains, volume included; only the first ChannelsOf(CurrentOutputLayout()) are heard.
using SpeakerGains = std::array<float, kMaxOutChannels>;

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

// Once per refresh: hands the mixer every command sent since the last Pump, all applied before its next mixing pass,
// then decodes the open streams ahead of playback, a bounded chunk each.
void Pump();

// A 3D sound at (right, ahead) of the listener, in blocks, as the game passes it (x, -y): full volume within minDist,
// quieter as minDist / distance out to maxDist.
struct Source3d
{
    float right = 0.0f;
    float ahead = 0.0f;
    float minDist = 1.0f;
    float maxDist = 16.0f;
};
// 3D placement, defined by the sound3d slice or by its off stub.
namespace Placement3d
{
// False when sound3d is compiled out: the game is then offered no 3D provider and keeps its 2D sound.
bool Available();
// Where a 3D sound reaches each speaker; called on the game thread for every 3D sound started or moved, only when
// Available.
SpeakerGains Place(const Source3d& source, Volume volume, OutputLayout layout);
} // namespace Placement3d
} // namespace PortAudio

namespace PortSound
{
bool RegisterNatives(JNIEnv* env);
} // namespace PortSound
