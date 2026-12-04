// Natives of com.gta2.android.port.settings: the game options from the settings screen, and the in-game request to open
// that screen.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "settings/game_options.h"
#include "settings/settings.h"

#include <jni.h>

#include <array>
#include <optional>

#include "common/gta2_assert.h"
#include "controls/controls.h"
#include "game/game.h"

namespace
{
constexpr const char* kClass = "com/gta2/android/port/settings/SettingsNative";

jclass gSettingsClass = nullptr;
jmethodID gOnOpenGameSettings = nullptr;

void ApplyGameOptionsNative(JNIEnv* /*unused*/, jobject /*unused*/, jboolean duskLighting, jboolean explodingScores,
                            jboolean maxFrameRate, jboolean showPlayerNames, jint textSpeed, jint gamma, jint sfxVolume,
                            jint musicVolume, jboolean sound3d)
{
    const std::optional<PortSettings::GameOptions> options =
        PortSettings::GameOptions::Of({.duskLighting = duskLighting != JNI_FALSE,
                                       .explodingScores = explodingScores != JNI_FALSE,
                                       .maxFrameRate = maxFrameRate != JNI_FALSE,
                                       .showPlayerNames = showPlayerNames != JNI_FALSE,
                                       .textSpeed = textSpeed,
                                       .gamma = gamma,
                                       .sfxVolume = sfxVolume,
                                       .musicVolume = musicVolume,
                                       .sound3d = sound3d != JNI_FALSE});
    GTA2_ASSERT(options.has_value(), "game options out of range: text speed %d, gamma %d, volumes %d and %d", textSpeed,
                gamma, sfxVolume, musicVolume);
    PortSettings::ApplyGameOptions(*options);
}
} // namespace

void PortSettings::OpenGameSettings()
{
    JNIEnv* env = Jni::Env();
    if ((env == nullptr) || (gSettingsClass == nullptr) || (gOnOpenGameSettings == nullptr))
    {
        return;
    }
    PortControls::ReleaseAllKeys();
    PortGame::Pause();
    env->CallStaticVoidMethod(gSettingsClass, gOnOpenGameSettings); // NOLINT(cppcoreguidelines-pro-type-vararg): JNI
}

auto PortSettings::RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("applyGameOptions", "(ZZZZIIIIZ)V", ApplyGameOptionsNative),
    });
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gSettingsClass = Jni::GlobalClass(env, kClass);
    gOnOpenGameSettings =
        (gSettingsClass != nullptr) ? env->GetStaticMethodID(gSettingsClass, "onOpenGameSettings", "()V") : nullptr;
    return gOnOpenGameSettings != nullptr;
}
