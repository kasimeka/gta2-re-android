#include "sound3d/sound3d.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace PortSound3d
{
namespace
{
constexpr float kPi = std::numbers::pi_v<float>;
// Within this many blocks a sound is on the listener: spread over the front instead of swinging round as it passes.
constexpr float kOnListener = 1.0f;
// Behind the listener a stereo output has no rear speakers: a little quieter there tells it apart.
constexpr float kStereoBehind = 0.8f;

enum Speaker
{
    kFL,
    kFR,
    kFC,
    kLFE,
    kBL,
    kBR
};

// 5.1 speakers clockwise from straight ahead, at their standard angles (ITU-R BS.775), radians.
struct RingSpeaker
{
    Speaker speaker;
    float angle;
};
constexpr std::array<RingSpeaker, 6> kRing = {{
    {kFC, 0.0f},
    {kFR, 30.0f * kPi / 180.0f},
    {kBR, 110.0f * kPi / 180.0f},
    {kBL, 250.0f * kPi / 180.0f},
    {kFL, 330.0f * kPi / 180.0f},
    {kFC, 2.0f * kPi},
}};

// Inverse distance falloff as DirectSound3D does it: full within minDist, held at its quietest beyond maxDist.
float Falloff(float distance, float minDist, float maxDist)
{
    const float near = std::max(minDist, 0.01f);
    return near / std::clamp(distance, near, std::max(maxDist, near));
}

// Constant-power pan of one source between the two speakers either side of azimuth (0 ahead, clockwise).
SpeakerGains Surround(float azimuth)
{
    const auto next = std::find_if(kRing.begin() + 1, kRing.end(), [azimuth](const RingSpeaker& s) { return azimuth <= s.angle; });
    const RingSpeaker& to = next == kRing.end() ? kRing.back() : *next;
    const RingSpeaker& from = *(next == kRing.end() ? kRing.end() - 2 : next - 1);
    const float t = (azimuth - from.angle) / (to.angle - from.angle);
    SpeakerGains g{};
    g[from.speaker] += std::cos(t * kPi / 2.0f);
    g[to.speaker] += std::sin(t * kPi / 2.0f);
    return g;
}

SpeakerGains Stereo(float azimuth)
{
    const float side = std::sin(azimuth); // -1 left .. 1 right
    const float behind = std::cos(azimuth) < 0.0f ? kStereoBehind : 1.0f;
    SpeakerGains g{};
    g[kFL] = std::sqrt(0.5f * (1.0f - side)) * behind;
    g[kFR] = std::sqrt(0.5f * (1.0f + side)) * behind;
    return g;
}

// Straight ahead and centred: what a sound on the listener blends towards.
SpeakerGains Centre(int outputChannels)
{
    return outputChannels == 6 ? Surround(0.0f) : Stereo(0.0f);
}
} // namespace

bool Available()
{
    return true;
}

SpeakerGains Place(float right, float ahead, float minDist, float maxDist, int volume, int outputChannels)
{
    const float distance = std::hypot(right, ahead);
    const float azimuth = std::fmod(std::atan2(right, ahead) + 2.0f * kPi, 2.0f * kPi);
    const SpeakerGains placed = outputChannels == 6 ? Surround(azimuth) : Stereo(azimuth);
    const SpeakerGains centre = Centre(outputChannels);
    const float onListener = std::clamp(1.0f - distance / kOnListener, 0.0f, 1.0f);
    const float level = std::clamp(volume, 0, 127) / 127.0f * Falloff(distance, minDist, maxDist);
    SpeakerGains out{};
    std::transform(placed.begin(), placed.end(), centre.begin(), out.begin(),
                   [&](float p, float c) { return level * (p + (c - p) * onListener); });
    return out;
}
} // namespace PortSound3d
