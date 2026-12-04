// Natives of com.gta2.android.mods.radar.map: the fingers' drags and pinches on the pause map, and whether it shows.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "radar/map/pause_map.h"
#include "radar/map/pause_map_layout.h"
#include "radar/radar.h"

#include <jni.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"

namespace
{
constexpr const char* kClass = "com/gta2/android/mods/radar/map/PauseMapNative";

jclass gPauseMapClass = nullptr;
jmethodID gOnShown = nullptr;
// What Kotlin was last told; none until the first frame, so that one is always sent.
std::optional<bool> gLastSent;

void PanPauseMap(JNIEnv* /*unused*/, jobject /*unused*/, jfloat dxPixels, jfloat dyPixels)
{
    PortRadarMap::Pan(dxPixels, dyPixels);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): PauseMapNative.zoomPauseMap's order, its focus as x then y
void ZoomPauseMap(JNIEnv* /*unused*/, jobject /*unused*/, jfloat factor, jfloat focusX, jfloat focusY)
{
    // Kotlin's ratio of two finger spans; a span of nothing gives no zoom.
    if (const std::optional<PortRadarMap::ZoomFactor> zoom = PortRadarMap::ZoomFactor::Of(factor))
    {
        PortRadarMap::Zoom(*zoom, focusX, focusY);
    }
}

void RecentrePauseMap(JNIEnv* /*unused*/, jobject /*unused*/)
{
    PortRadarMap::Recentre();
}
} // namespace

void PortRadarMap::AfterFrame(JNIEnv* env)
{
    const bool shown = PortRadar::PauseMapShown();
    if (gOnShown == nullptr || gLastSent == shown)
    {
        return;
    }
    gLastSent = shown;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): JNI's Call*Method takes C varargs
    env->CallStaticVoidMethod(gPauseMapClass, gOnShown, static_cast<jboolean>(shown));
    if (env->ExceptionCheck() != 0U)
    {
        env->ExceptionDescribe();
        GTA2_ASSERT(false, "PauseMapNative.onPauseMapShown(%d) threw", static_cast<int>(shown));
    }
}

void PortRadarMap::ResendShown()
{
    gLastSent.reset();
}

auto PortRadarMap::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("panPauseMap", "(FF)V", PanPauseMap),
        Jni::Native("zoomPauseMap", "(FFF)V", ZoomPauseMap),
        Jni::Native("recentrePauseMap", "()V", RecentrePauseMap),
    });
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gPauseMapClass = Jni::GlobalClass(env, kClass);
    gOnShown =
        (gPauseMapClass != nullptr) ? env->GetStaticMethodID(gPauseMapClass, "onPauseMapShown", "(Z)V") : nullptr;
    return gOnShown != nullptr;
}
