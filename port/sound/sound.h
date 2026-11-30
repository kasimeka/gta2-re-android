// The sound slice's facade: the AAudio output's lifecycle and settings, and the 3D placement the sound3d slice
// provides for the game's 3D sounds. The game's sources are gnu++17 and see only the first part.
#pragma once

namespace PortSound
{
// Called by the game (cSampleManager::LoadWavSdtData_58E980) before it reads a sound bank over the one in memory:
// stops every sample voice, since voices play their PCM in place there, and returns once the mixer no longer reads it.
void BeforeBankReload();
} // namespace PortSound

#if __cplusplus > 201703L
#include <jni.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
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

// A voice's gain on one output channel, 0..1: silent by default, and Of clamps (NaN to silence), so no voice is mixed
// above unity whatever the maths that computed it.
class UnitGain
{
  public:
    constexpr UnitGain() = default;
    static constexpr UnitGain Of(float gain)
    {
        return UnitGain{gain >= 0.0f ? std::min(gain, 1.0f) : 0.0f};
    }
    [[nodiscard]] constexpr float Value() const
    {
        return mValue;
    }

  private:
    explicit constexpr UnitGain(float value) : mValue(value)
    {
    }
    float mValue = 0.0f;
};
static_assert(UnitGain::Of(2.5f).Value() == 1.0f && UnitGain::Of(-1.0f).Value() == 0.0f);
static_assert(UnitGain::Of(std::numeric_limits<float>::quiet_NaN()).Value() == 0.0f);
static_assert(UnitGain{}.Value() == 0.0f);

// A sound placed around the listener (3D): its mono downmix reaches each output speaker (FL, FR, FC, LFE, BL, BR)
// at these gains, volume included; only the first ChannelsOf(CurrentOutputLayout()) are heard.
using SpeakerGains = std::array<UnitGain, kMaxOutChannels>;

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
#endif
