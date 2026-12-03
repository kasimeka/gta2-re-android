// Natives of com.gta2.android.churcharrow: whether the church arrow shows.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "churcharrow/church_arrow.h"

#include <jni.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"

using PortChurchArrow::ChurchArrow;

namespace
{
constexpr auto ModeOf(jint modeId) -> std::optional<ChurchArrow>
{
    switch (modeId)
    {
    case static_cast<jint>(ChurchArrow::Hidden):
        return ChurchArrow::Hidden;
    case static_cast<jint>(ChurchArrow::Shown):
        return ChurchArrow::Shown;
    default:
        return std::nullopt;
    }
}
static_assert(ModeOf(1) == ChurchArrow::Shown && !ModeOf(2));

void SetChurchArrow(JNIEnv* /*unused*/, jobject /*unused*/, jint modeId)
{
    const std::optional<ChurchArrow> mode = ModeOf(modeId);
    GTA2_ASSERT(mode.has_value(), "unknown church arrow id %d", modeId);
    PortChurchArrow::SetMode(*mode);
}
} // namespace

auto PortChurchArrow::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setChurchArrow", "(I)V", SetChurchArrow),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/churcharrow/ChurchArrowNative", kMethods);
}
