// Game options from the settings screen, written to the game's registry, and the in-game request to
// open that screen.
#include <windows.h>

#include <variant>

#include "common/jni_registry.h"
#include "controls/controls.h"
#include "game/game.h"
#include "settings/game_registry.h"
#include "settings/settings.h"

#include "Frontend.hpp"
#include "Hud.hpp"
#include "debug.hpp"
#include "root_sound.hpp"

void __stdcall Init_FrameRateLightingAndExplodingScores_5D8EB0();
extern "C" void gta2_port_reg_set_dword(const char* path, const char* name, DWORD value);
extern "C" void gta2_port_reg_set_string(const char* path, const char* name, const char* value);
extern "C" void gta2_port_reg_delete(const char* path, const char* name);

namespace
{
constexpr const char* kClass = "com/gta2/android/settings/SettingsNative";

jclass gSettingsClass = nullptr;
jmethodID gOnOpenGameSettings = nullptr;
// The 3D sound setting last applied to the running game; -1 before the first apply.
jint gApplied3dSound = -1;

void ApplyGameOptions(JNIEnv*, jobject, jint lighting, jint explodingScores, jint maxFrameRate, jint showPlayerNames,
                      jint textSpeed, jint gamma, jint sfxVol, jint cdVol, jint do3dSound, jint playMovie)
{
    using PortSettings::PathOf;
    using PortSettings::RegistryKey;
    // Stored where the game reads each one: Init_FrameRateLightingAndExplodingScores_5D8EB0 below and the game's own
    // later reads (3D sound, volumes) take them from there.
    const char* screen = PathOf(RegistryKey::Screen);
    const char* sound = PathOf(RegistryKey::Sound);
    const char* network = PathOf(RegistryKey::Network);
    const char* option = PathOf(RegistryKey::Option);
    gta2_port_reg_set_dword(screen, "lighting", static_cast<DWORD>(lighting));
    gta2_port_reg_set_dword(screen, "exploding_on", static_cast<DWORD>(explodingScores));
    gta2_port_reg_set_dword(screen, "max_frame_rate", static_cast<DWORD>(maxFrameRate));
    gta2_port_reg_set_dword(network, "show_player_names", static_cast<DWORD>(showPlayerNames));
    gta2_port_reg_set_dword(option, "text_speed", static_cast<DWORD>(textSpeed));
    gta2_port_reg_set_dword(screen, "gamma", static_cast<DWORD>(gamma));
    gta2_port_reg_set_dword(screen, "do_play_movie", static_cast<DWORD>(playMovie));

    gta2_port_reg_set_dword(sound, "SFXVol", static_cast<DWORD>(sfxVol));
    gta2_port_reg_set_dword(sound, "CDVol", static_cast<DWORD>(cdVol));
    // 3D sound is on when the value exists at all, whatever it holds.
    if (do3dSound)
    {
        gta2_port_reg_set_dword(sound, "do_3d_sound", 1);
    }
    else
    {
        gta2_port_reg_delete(sound, "do_3d_sound");
    }

    if (!PortGame::IsStarted())
    {
        return;
    }
    // Apply everything to the running game; the game itself only reads most of these at start-up.
    Init_FrameRateLightingAndExplodingScores_5D8EB0(); // frame rate limit, dusk lighting, exploding scores
    SetGamma_5D9910(gamma);
    gRoot_sound_66B038.SetSfxVol_40F0B0(static_cast<u8>(sfxVol));
    gRoot_sound_66B038.SetCDVol_40F0F0(static_cast<u8>(cdVol));
    // Switching 3D sound reallocates every sound channel, cutting off what plays (a car's engine), and without a 3D
    // provider it falls back and reallocates again on every apply: only switch it when the setting changes.
    if (gApplied3dSound != do3dSound)
    {
        gApplied3dSound = do3dSound;
        gRoot_sound_66B038.Set3DSound_40F160(do3dSound != 0);
        bDo_3d_sound_67D6C2 = do3dSound != 0;
    }
    bShow_player_names_67D54C = showPlayerNames != 0;
    if (gHud_2B00_706620)
    {
        gHud_2B00_706620->field_13C4_text_speed = static_cast<u32>(textSpeed);
    }
}
} // namespace

// Called by the game (03-android patch) when the player picks the settings entry in the frontend.
extern "C" void gta2_port_open_manager_ui()
{
    JNIEnv* env = Jni::Env();
    if (!env || !gSettingsClass || !gOnOpenGameSettings)
    {
        return;
    }
    PortControls::ReleaseAllKeys();
    PortGame::SetPaused(true);
    env->CallStaticVoidMethod(gSettingsClass, gOnOpenGameSettings);
}

namespace PortSettings
{
namespace
{
struct WriteValue
{
    const char* path;
    const char* name;
    void operator()(DWORD value) const { gta2_port_reg_set_dword(path, name, value); }
    void operator()(const char* value) const { gta2_port_reg_set_string(path, name, value); }
};
} // namespace

void SeedRegistryDefaults()
{
    for (const RegistryDefault& d : kRegistryDefaults)
    {
        std::visit(WriteValue{PathOf(d.key), d.name}, d.value);
    }
}

bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"applyGameOptions", "(IIIIIIIIII)V", reinterpret_cast<void*>(ApplyGameOptions)},
    };
    if (!Jni::RegisterNatives(env, kClass, kMethods))
    {
        return false;
    }
    gSettingsClass = Jni::GlobalClass(env, kClass);
    gOnOpenGameSettings = gSettingsClass ? env->GetStaticMethodID(gSettingsClass, "onOpenGameSettings", "()V") : nullptr;
    return gOnOpenGameSettings != nullptr;
}
} // namespace PortSettings
