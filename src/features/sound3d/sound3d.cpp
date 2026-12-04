// 3D sound: the game's own 3D mode (sound_obj, cSampleManager) hands each sound's place to a DirectSound3D-style
// provider. This slice is that provider's placement: where a sound is around the listener becomes a gain for each
// output speaker, stereo or 5.1. The output is 5.1 when the system can spatialize it (Android's Spatializer, for
// headphones); the Kotlin side finds that out (com.gta2.android.features.sound3d). The slice defines the sound slice's
// PortAudio::Placement3d; sound3d_off.cpp does when it is compiled out.
#include "sound/sound.h"

#include <algorithm>
#include <iterator>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>

namespace PortSound3d
{
namespace
{
using PortAudio::OutputLayout;
using PortAudio::SpeakerGains;
using PortAudio::UnitGain;
using PortAudio::Volume;

constexpr float kPi = std::numbers::pi_v<float>;
// Within this many blocks a sound is on the listener: spread over the front instead of swinging round as it passes.
constexpr float kOnListener = 1.0F;
// Behind the listener a stereo output has no rear speakers: a little quieter there tells it apart.
constexpr float kStereoBehind = 0.8F;
// The nearest a source's full-volume radius may be: keeps the falloff's division finite.
constexpr float kMinNearDist = 0.01F;

// Speakers in output channel order.
enum class Speaker : uint8_t
{
    FL,
    FR,
    FC,
    LFE,
    BL,
    BR,
};

// Where a source pans to, a weight per speaker in output channel order, before its level is applied.
using Pans = std::array<float, PortAudio::kMaxOutChannels>;

auto GainOf(Pans& gains, Speaker speaker) -> float&
{
    return gains[std::to_underlying(speaker)];
}

// 5.1 speakers clockwise from straight ahead, at their standard angles (ITU-R BS.775), radians.
struct RingSpeaker
{
    Speaker speaker;
    float angle;
};
constexpr std::array<RingSpeaker, 6> kRing = {{
    {.speaker = Speaker::FC, .angle = 0.0F},
    {.speaker = Speaker::FR, .angle = 30.0F * kPi / 180.0F},
    {.speaker = Speaker::BR, .angle = 110.0F * kPi / 180.0F},
    {.speaker = Speaker::BL, .angle = 250.0F * kPi / 180.0F},
    {.speaker = Speaker::FL, .angle = 330.0F * kPi / 180.0F},
    {.speaker = Speaker::FC, .angle = 2.0F * kPi},
}};

// A quarter turn: constant-power pans sweep cos/sin across it.
constexpr float kHalfPi = kPi / 2.0F;
// Each of a constant-power pair's two powers when centred.
constexpr float kHalfPower = 0.5F;

// Inverse distance falloff as DirectSound3D does it: full within minDist, held at its quietest beyond maxDist.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the distance model's own three distances, named at each call
auto Falloff(float distance, float minDist, float maxDist) -> float
{
    const float near = std::max(minDist, kMinNearDist);
    return near / std::clamp(distance, near, std::max(maxDist, near));
}

// Constant-power pan of one source between the two speakers either side of azimuth (0 ahead, clockwise).
auto Surround(float azimuth) -> Pans
{
    const auto* const next = std::find_if(kRing.begin() + 1, kRing.end(),
                                          [azimuth](const RingSpeaker& speaker) { return azimuth <= speaker.angle; });
    const RingSpeaker& towards = next == kRing.end() ? kRing.back() : *next;
    const RingSpeaker& from = *std::prev(next == kRing.end() ? std::prev(kRing.end()) : next);
    const float t = (azimuth - from.angle) / (towards.angle - from.angle);
    Pans g{};
    GainOf(g, from.speaker) += std::cos(t * kHalfPi);
    GainOf(g, towards.speaker) += std::sin(t * kHalfPi);
    return g;
}

auto Stereo(float azimuth) -> Pans
{
    const float side = std::sin(azimuth); // -1 left .. 1 right
    const float behind = std::cos(azimuth) < 0.0F ? kStereoBehind : 1.0F;
    Pans g{};
    GainOf(g, Speaker::FL) = std::sqrt(kHalfPower * (1.0F - side)) * behind;
    GainOf(g, Speaker::FR) = std::sqrt(kHalfPower * (1.0F + side)) * behind;
    return g;
}

auto PannedTo(float azimuth, OutputLayout layout) -> Pans
{
    switch (layout)
    {
    case OutputLayout::Stereo:
        return Stereo(azimuth);
    case OutputLayout::Surround51:
        return Surround(azimuth);
    }
    std::unreachable();
}

auto Place(const PortAudio::Source3d& source, Volume volume, OutputLayout layout) -> SpeakerGains
{
    const float distance = std::hypot(source.right, source.ahead);
    const float azimuth = std::fmod(std::atan2(source.right, source.ahead) + (2.0F * kPi), 2.0F * kPi);
    const Pans placed = PannedTo(azimuth, layout);
    // Straight ahead and centred: what a sound on the listener blends towards.
    const Pans centre = PannedTo(0.0F, layout);
    const float onListener = std::clamp(1.0F - (distance / kOnListener), 0.0F, 1.0F);
    const float level = volume.Gain() * Falloff(distance, source.minDist, source.maxDist);
    SpeakerGains out{};
    std::ranges::transform(placed, centre, out.begin(), [&](float placedGain, float centreGain) {
        return UnitGain::Of(level * (placedGain + (centreGain - placedGain) * onListener));
    });
    return out;
}
} // namespace
} // namespace PortSound3d

auto PortAudio::Placement3d::Available() -> bool
{
    return true;
}

auto PortAudio::Placement3d::Place(const Source3d& source, Volume volume, OutputLayout layout)
    -> PortAudio::SpeakerGains
{
    return PortSound3d::Place(source, volume, layout);
}
