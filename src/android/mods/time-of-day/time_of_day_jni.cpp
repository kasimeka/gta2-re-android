// Natives of com.gta2.android.mods.timeofday: always dusk, always noon or the day/night cycle.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "time-of-day/time_of_day.h"

#include <jni.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"

using PortTimeOfDay::Setting;

namespace
{
constexpr auto SettingOf(jint id) -> std::optional<Setting>
{
    switch (id)
    {
    case static_cast<jint>(Setting::Cycle):
        return Setting::Cycle;
    case static_cast<jint>(Setting::Dusk):
        return Setting::Dusk;
    case static_cast<jint>(Setting::Noon):
        return Setting::Noon;
    default:
        return std::nullopt;
    }
}
static_assert(SettingOf(2) == Setting::Noon && !SettingOf(3));

void SetTimeOfDay(JNIEnv* /*unused*/, jobject /*unused*/, jint id)
{
    const std::optional<Setting> setting = SettingOf(id);
    GTA2_ASSERT(setting.has_value(), "unknown time of day id %d", id);
    PortTimeOfDay::Set(*setting);
}
} // namespace

auto PortTimeOfDay::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setTimeOfDay", "(I)V", SetTimeOfDay),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/mods/timeofday/TimeOfDayNative", kMethods);
}
