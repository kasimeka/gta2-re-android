// Natives of com.gta2.android.settings: the game options from the settings screen, and the in-game request to open
// that screen.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "settings/game_options.h"
#include "settings/settings.h"

#include <jni.h>

#include <array>
#include <cstdint>

#include "common/gta2_assert.h"
#include "controls/controls.h"
#include "game/game.h"

namespace
{
constexpr const char* kClass = "com/gta2/android/settings/SettingsNative";

jclass gSettingsClass = nullptr;
jmethodID gOnOpenGameSettings = nullptr;

auto ParseGameOptions(jboolean duskLighting, jboolean explodingScores, jboolean maxFrameRate, jboolean showPlayerNames,
                      jint textSpeed, jint gamma, jint sfxVolume, jint musicVolume, jboolean sound3d)
    -> PortSettings::GameOptions
{
    GTA2_ASSERT(textSpeed >= PortSettings::kMinTextSpeed && textSpeed <= PortSettings::kMaxTextSpeed,
                "text speed %d outside %d..%d", textSpeed, PortSettings::kMinTextSpeed, PortSettings::kMaxTextSpeed);
    GTA2_ASSERT(gamma >= 0 && gamma <= PortSettings::kMaxGamma, "gamma %d outside 0..%d", gamma,
                PortSettings::kMaxGamma);
    GTA2_ASSERT(sfxVolume >= 0 && sfxVolume <= PortSettings::kMaxVolume, "sfx volume %d outside 0..%d", sfxVolume,
                PortSettings::kMaxVolume);
    GTA2_ASSERT(musicVolume >= 0 && musicVolume <= PortSettings::kMaxVolume, "music volume %d outside 0..%d",
                musicVolume, PortSettings::kMaxVolume);
    return {
        .duskLighting = duskLighting != JNI_FALSE,
        .explodingScores = explodingScores != JNI_FALSE,
        .maxFrameRate = maxFrameRate != JNI_FALSE,
        .showPlayerNames = showPlayerNames != JNI_FALSE,
        .textSpeed = static_cast<uint32_t>(textSpeed),
        .gamma = gamma,
        .sfxVolume = static_cast<uint8_t>(sfxVolume),
        .musicVolume = static_cast<uint8_t>(musicVolume),
        .sound3d = sound3d != JNI_FALSE,
    };
}

void ApplyGameOptionsNative(JNIEnv* /*unused*/, jobject /*unused*/, jboolean duskLighting, jboolean explodingScores,
                            jboolean maxFrameRate, jboolean showPlayerNames, jint textSpeed, jint gamma, jint sfxVolume,
                            jint musicVolume, jboolean sound3d)
{
    PortSettings::ApplyGameOptions(ParseGameOptions(duskLighting, explodingScores, maxFrameRate, showPlayerNames,
                                                    textSpeed, gamma, sfxVolume, musicVolume, sound3d));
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
