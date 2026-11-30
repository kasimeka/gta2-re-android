// Game options from the settings screen, written to the game's registry, and the in-game request to
// open that screen.
#include <windows.h>

#include <array>
#include <cstddef>
#include <optional>
#include <variant>

#include "common/jni_registry.h"
#include "common/overloaded.h"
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

using PortSettings::RegistryKey;

jclass gSettingsClass = nullptr;
jmethodID gOnOpenGameSettings = nullptr;
// The 3D sound setting last applied to the running game; none before the first apply.
std::optional<bool> gApplied3dSound;

// The ranges Kotlin's SettingLimits keeps each number in.
constexpr jint kMinTextSpeed = 1;
constexpr jint kMaxTextSpeed = 5;
constexpr jint kMaxGamma = 20;
constexpr jint kMaxVolume = 127;

struct GameOptions
{
    bool duskLighting;
    bool explodingScores;
    bool maxFrameRate;
    bool showPlayerNames;
    u32 textSpeed; // kMinTextSpeed..kMaxTextSpeed
    s32 gamma;     // 0..kMaxGamma
    u8 sfxVolume;  // 0..kMaxVolume
    u8 musicVolume;
    bool sound3d;
    bool playIntroMovie;
};

struct Remove
{
};
// A registry value set to a number, or removed.
using RegistryChange = std::variant<DWORD, Remove>;
struct RegistryWrite
{
    RegistryKey key;
    const char* name;
    RegistryChange change;
};
constexpr std::size_t kGameOptionWrites = 10;

// Each option stored where the game reads it: Init_FrameRateLightingAndExplodingScores_5D8EB0 and the game's own
// later reads (3D sound, volumes) take them from there.
constexpr std::array<RegistryWrite, kGameOptionWrites> RegistryWrites(const GameOptions& o)
{
    return {{
        {RegistryKey::Screen, "lighting", DWORD{o.duskLighting}},
        {RegistryKey::Screen, "exploding_on", DWORD{o.explodingScores}},
        {RegistryKey::Screen, "max_frame_rate", DWORD{o.maxFrameRate}},
        {RegistryKey::Network, "show_player_names", DWORD{o.showPlayerNames}},
        {RegistryKey::Option, "text_speed", DWORD{o.textSpeed}},
        {RegistryKey::Screen, "gamma", static_cast<DWORD>(o.gamma)},
        {RegistryKey::Screen, "do_play_movie", DWORD{o.playIntroMovie}},
        {RegistryKey::Sound, "SFXVol", DWORD{o.sfxVolume}},
        {RegistryKey::Sound, "CDVol", DWORD{o.musicVolume}},
        // 3D sound is on when the value exists at all, whatever it holds.
        {RegistryKey::Sound, "do_3d_sound", o.sound3d ? RegistryChange{DWORD{1}} : RegistryChange{Remove{}}},
    }};
}
static_assert(std::holds_alternative<Remove>(RegistryWrites(GameOptions{}).back().change));

GameOptions ParseGameOptions(jboolean duskLighting, jboolean explodingScores, jboolean maxFrameRate, jboolean showPlayerNames,
                             jint textSpeed, jint gamma, jint sfxVolume, jint musicVolume, jboolean sound3d, jboolean playIntroMovie)
{
    GTA2_ASSERT(textSpeed >= kMinTextSpeed && textSpeed <= kMaxTextSpeed, "text speed %d outside %d..%d", textSpeed,
                kMinTextSpeed, kMaxTextSpeed);
    GTA2_ASSERT(gamma >= 0 && gamma <= kMaxGamma, "gamma %d outside 0..%d", gamma, kMaxGamma);
    GTA2_ASSERT(sfxVolume >= 0 && sfxVolume <= kMaxVolume, "sfx volume %d outside 0..%d", sfxVolume, kMaxVolume);
    GTA2_ASSERT(musicVolume >= 0 && musicVolume <= kMaxVolume, "music volume %d outside 0..%d", musicVolume, kMaxVolume);
    return {
        .duskLighting = duskLighting != JNI_FALSE,
        .explodingScores = explodingScores != JNI_FALSE,
        .maxFrameRate = maxFrameRate != JNI_FALSE,
        .showPlayerNames = showPlayerNames != JNI_FALSE,
        .textSpeed = static_cast<u32>(textSpeed),
        .gamma = gamma,
        .sfxVolume = static_cast<u8>(sfxVolume),
        .musicVolume = static_cast<u8>(musicVolume),
        .sound3d = sound3d != JNI_FALSE,
        .playIntroMovie = playIntroMovie != JNI_FALSE,
    };
}

void Write(const RegistryWrite& w)
{
    const char* path = PortSettings::PathOf(w.key);
    std::visit(Overloaded{
                   [&](DWORD value) { gta2_port_reg_set_dword(path, w.name, value); },
                   [&](Remove) { gta2_port_reg_delete(path, w.name); },
               },
               w.change);
}

// Applies everything to the running game, which itself only reads most of these at start-up.
void ApplyToRunningGame(const GameOptions& o)
{
    Init_FrameRateLightingAndExplodingScores_5D8EB0(); // frame rate limit, dusk lighting, exploding scores
    SetGamma_5D9910(o.gamma);
    gRoot_sound_66B038.SetSfxVol_40F0B0(o.sfxVolume);
    gRoot_sound_66B038.SetCDVol_40F0F0(o.musicVolume);
    // Switching 3D sound reallocates every sound channel, cutting off what plays (a car's engine), and without a 3D
    // provider it falls back and reallocates again on every apply: only switch it when the setting changes.
    if (gApplied3dSound != o.sound3d)
    {
        gApplied3dSound = o.sound3d;
        gRoot_sound_66B038.Set3DSound_40F160(o.sound3d);
        bDo_3d_sound_67D6C2 = o.sound3d;
    }
    bShow_player_names_67D54C = o.showPlayerNames;
    if (gHud_2B00_706620)
    {
        gHud_2B00_706620->field_13C4_text_speed = o.textSpeed;
    }
}

void ApplyGameOptions(JNIEnv*, jobject, jboolean duskLighting, jboolean explodingScores, jboolean maxFrameRate,
                      jboolean showPlayerNames, jint textSpeed, jint gamma, jint sfxVolume, jint musicVolume, jboolean sound3d,
                      jboolean playIntroMovie)
{
    const GameOptions options = ParseGameOptions(duskLighting, explodingScores, maxFrameRate, showPlayerNames, textSpeed,
                                                 gamma, sfxVolume, musicVolume, sound3d, playIntroMovie);
    for (const RegistryWrite& w : RegistryWrites(options))
    {
        Write(w);
    }
    if (PortGame::IsStarted())
    {
        ApplyToRunningGame(options);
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
        {"applyGameOptions", "(ZZZZIIIIZZ)V", reinterpret_cast<void*>(ApplyGameOptions)},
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
