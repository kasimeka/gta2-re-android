// Natives of com.gta2.android.mods.radar: whether the radar shows.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "radar/radar.h"

#include <jni.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"

using PortRadar::RadarMode;

namespace
{
constexpr auto ModeOf(jint modeId) -> std::optional<RadarMode>
{
    switch (modeId)
    {
    case static_cast<jint>(RadarMode::Hidden):
        return RadarMode::Hidden;
    case static_cast<jint>(RadarMode::Shown):
        return RadarMode::Shown;
    default:
        return std::nullopt;
    }
}
static_assert(ModeOf(1) == RadarMode::Shown && !ModeOf(2));

void SetRadar(JNIEnv* /*unused*/, jobject /*unused*/, jint modeId)
{
    const std::optional<RadarMode> mode = ModeOf(modeId);
    GTA2_ASSERT(mode.has_value(), "unknown radar id %d", modeId);
    PortRadar::SetMode(*mode);
}
} // namespace

auto PortRadar::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setRadar", "(I)V", SetRadar),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/mods/radar/RadarNative", kMethods);
}
