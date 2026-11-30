#include "sound3d/sound3d.h"

#include <algorithm>
#include <array>
#include <cmath>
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
constexpr float kOnListener = 1.0f;
// Behind the listener a stereo output has no rear speakers: a little quieter there tells it apart.
constexpr float kStereoBehind = 0.8f;
// The nearest a source's full-volume radius may be: keeps the falloff's division finite.
constexpr float kMinNearDist = 0.01f;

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

float& GainOf(Pans& gains, Speaker speaker)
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
    {Speaker::FC, 0.0f},
    {Speaker::FR, 30.0f * kPi / 180.0f},
    {Speaker::BR, 110.0f * kPi / 180.0f},
    {Speaker::BL, 250.0f * kPi / 180.0f},
    {Speaker::FL, 330.0f * kPi / 180.0f},
    {Speaker::FC, 2.0f * kPi},
}};

// Inverse distance falloff as DirectSound3D does it: full within minDist, held at its quietest beyond maxDist.
float Falloff(float distance, float minDist, float maxDist)
{
    const float near = std::max(minDist, kMinNearDist);
    return near / std::clamp(distance, near, std::max(maxDist, near));
}

// Constant-power pan of one source between the two speakers either side of azimuth (0 ahead, clockwise).
Pans Surround(float azimuth)
{
    const auto next =
        std::find_if(kRing.begin() + 1, kRing.end(), [azimuth](const RingSpeaker& s) { return azimuth <= s.angle; });
    const RingSpeaker& to = next == kRing.end() ? kRing.back() : *next;
    const RingSpeaker& from = *(next == kRing.end() ? kRing.end() - 2 : next - 1);
    const float t = (azimuth - from.angle) / (to.angle - from.angle);
    Pans g{};
    GainOf(g, from.speaker) += std::cos(t * kPi / 2.0f);
    GainOf(g, to.speaker) += std::sin(t * kPi / 2.0f);
    return g;
}

Pans Stereo(float azimuth)
{
    const float side = std::sin(azimuth); // -1 left .. 1 right
    const float behind = std::cos(azimuth) < 0.0f ? kStereoBehind : 1.0f;
    Pans g{};
    GainOf(g, Speaker::FL) = std::sqrt(0.5f * (1.0f - side)) * behind;
    GainOf(g, Speaker::FR) = std::sqrt(0.5f * (1.0f + side)) * behind;
    return g;
}

Pans PannedTo(float azimuth, OutputLayout layout)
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

SpeakerGains Place(const PortAudio::Source3d& source, Volume volume, OutputLayout layout)
{
    const float distance = std::hypot(source.right, source.ahead);
    const float azimuth = std::fmod(std::atan2(source.right, source.ahead) + 2.0f * kPi, 2.0f * kPi);
    const Pans placed = PannedTo(azimuth, layout);
    // Straight ahead and centred: what a sound on the listener blends towards.
    const Pans centre = PannedTo(0.0f, layout);
    const float onListener = std::clamp(1.0f - distance / kOnListener, 0.0f, 1.0f);
    const float level = volume.Gain() * Falloff(distance, source.minDist, source.maxDist);
    SpeakerGains out{};
    std::transform(placed.begin(), placed.end(), centre.begin(), out.begin(),
                   [&](float p, float c) { return UnitGain::Of(level * (p + (c - p) * onListener)); });
    return out;
}
} // namespace
} // namespace PortSound3d

bool PortAudio::Placement3d::Available()
{
    return true;
}

PortAudio::SpeakerGains PortAudio::Placement3d::Place(const Source3d& source, Volume volume, OutputLayout layout)
{
    return PortSound3d::Place(source, volume, layout);
}
