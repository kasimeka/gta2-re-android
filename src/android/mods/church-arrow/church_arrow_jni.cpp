// Natives of com.gta2.android.mods.churcharrow: whether the church arrow shows.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "church-arrow/church_arrow.h"

#include <jni.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"

using PortChurchArrow::ChurchArrowMode;

namespace
{
constexpr auto ModeOf(jint modeId) -> std::optional<ChurchArrowMode>
{
    switch (modeId)
    {
    case static_cast<jint>(ChurchArrowMode::Hidden):
        return ChurchArrowMode::Hidden;
    case static_cast<jint>(ChurchArrowMode::Shown):
        return ChurchArrowMode::Shown;
    default:
        return std::nullopt;
    }
}
static_assert(ModeOf(1) == ChurchArrowMode::Shown && !ModeOf(2));

void SetChurchArrow(JNIEnv* /*unused*/, jobject /*unused*/, jint modeId)
{
    const std::optional<ChurchArrowMode> mode = ModeOf(modeId);
    GTA2_ASSERT(mode.has_value(), "unknown church arrow id %d", modeId);
    PortChurchArrow::SetMode(*mode);
}
} // namespace

auto PortChurchArrow::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setChurchArrow", "(I)V", SetChurchArrow),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/mods/churcharrow/ChurchArrowNative", kMethods);
}
