// Game options from the settings screen, written to the game's registry, and the in-game request to
// open that screen.
#include <windows.h>

#include "common/jni_registry.h"
#include "game/game.h"

void __stdcall Init_FrameRateLightingAndExplodingScores_5D8EB0();
extern "C" void gta2_port_reg_set_dword(const char* path, const char* name, DWORD value);
extern "C" void gta2_port_release_all_keys();

namespace
{
constexpr const char* kClass = "com/gta2/android/settings/SettingsNative";

jclass gSettingsClass = nullptr;
jmethodID gOnOpenGameSettings = nullptr;

void ApplyGameOptions(JNIEnv*, jobject, jint lighting, jint explodingScores, jint maxFrameRate, jint showPlayerNames,
                      jint textSpeed, jint gamma, jint sfxVol, jint cdVol, jint do3dSound, jint playMovie)
{
    const char* screen = "hkcu\\software\\dma design ltd\\gta2\\screen";
    const char* sound = "hkcu\\software\\dma design ltd\\gta2\\sound";
    gta2_port_reg_set_dword(screen, "lighting", static_cast<DWORD>(lighting));
    gta2_port_reg_set_dword(screen, "exploding_on", static_cast<DWORD>(explodingScores));
    gta2_port_reg_set_dword(screen, "max_frame_rate", static_cast<DWORD>(maxFrameRate));
    gta2_port_reg_set_dword(screen, "show_player_names", static_cast<DWORD>(showPlayerNames));
    gta2_port_reg_set_dword(screen, "text_speed", static_cast<DWORD>(textSpeed));
    gta2_port_reg_set_dword(screen, "gamma", static_cast<DWORD>(gamma));
    gta2_port_reg_set_dword(screen, "do_play_movie", static_cast<DWORD>(playMovie));

    gta2_port_reg_set_dword(sound, "SFXVol", static_cast<DWORD>(sfxVol));
    gta2_port_reg_set_dword(sound, "CDVol", static_cast<DWORD>(cdVol));
    gta2_port_reg_set_dword(sound, "do_3d_sound", static_cast<DWORD>(do3dSound));

    if (PortGame::IsStarted())
    {
        Init_FrameRateLightingAndExplodingScores_5D8EB0();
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
    gta2_port_release_all_keys();
    PortGame::SetPaused(true);
    env->CallStaticVoidMethod(gSettingsClass, gOnOpenGameSettings);
}

namespace PortSettings
{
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
