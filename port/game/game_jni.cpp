// Engine lifecycle: start, GL surface, one engine slice per frame, pause and shutdown.
#include <android/log.h>
#include <unistd.h>
#include <windows.h>

#include <optional>
#include <string>

#include "Game.hpp"
#include "winmain.hpp"
#include "common/jni_registry.h"
#include "common/port_api.h"
#include "controls/controls.h"
#include "game/game.h"
#include "rendering/frame.h"
#include "rendering/gl_renderer.h"
#include "rendering/interpolation.h"
#include "sound/audio.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_JNI", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_JNI", __VA_ARGS__)

int __stdcall WinMain_5E53F0(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd);
extern "C" int Gta2Port_RunLoopSlice();
extern "C" void Gta2Port_StaticInit();
extern "C" int gta2_port_get_view_width();
extern "C" void gta2_port_reg_set_dword(const char* path, const char* name, DWORD value);
extern "C" void gta2_port_reg_set_string(const char* path, const char* name, const char* value);

namespace PortDualScreen { void AfterFrame(JNIEnv* env); }

extern bool bDoFrontEnd_626B68;

namespace
{
constexpr int kRunning = 0x7FFFFFFF;
constexpr int kLoopContinues = -1;
// What drawFrame just showed; matches GameScreen ids in Kotlin, which picks each one's frame cap.
enum class GameScreen : jint
{
    Play = 0,
    Menus = 1, // the frontend: steps every 33 ms (Frontend::Run_4AEDB0) and draws nothing in between
};
// The frontend updates on one call and draws on the next; by its fourth call after an update it always draws
// (updates_since_render == 3), so this many slices bring every due frontend frame to the screen in one refresh.
constexpr int kMaxFrontendSlices = 4;
// A refresh slower than this during play is logged (GTA2_HITCH): two frames at 120 Hz, one and a half at 60.
constexpr double kHitchMs = 25.0;
bool gEngineStarted = false;
bool gPaused = false;
bool gExited = false;

void SeedDefaultRegistry()
{
    const char* hkcuScreen = "hkcu\\software\\dma design ltd\\gta2\\screen";
    const char* hklmScreen = "hklm\\software\\dma design ltd\\gta2\\screen";
    const char* hkcuSound = "hkcu\\software\\dma design ltd\\gta2\\sound";
    const char* hkcuOption = "hkcu\\software\\dma design ltd\\gta2\\option";
    const char* hkcuControl = "hkcu\\software\\dma design ltd\\gta2\\control";

    for (const char* screen : {hkcuScreen, hklmScreen})
    {
        gta2_port_reg_set_string(screen, "rendername", "d3ddll.dll");
        gta2_port_reg_set_string(screen, "videoname", "dmavideo.dll");
        gta2_port_reg_set_dword(screen, "window_width", 640);
        gta2_port_reg_set_dword(screen, "window_height", 480);
        gta2_port_reg_set_dword(screen, "full_width", 640);
        gta2_port_reg_set_dword(screen, "full_height", 480);
        gta2_port_reg_set_dword(screen, "start_mode", 0);
        gta2_port_reg_set_dword(screen, "lighting", 1);
        gta2_port_reg_set_dword(screen, "exploding_scores", 1);
        gta2_port_reg_set_dword(screen, "text_speed", 3);
        gta2_port_reg_set_dword(screen, "show_player_names", 1);
        gta2_port_reg_set_dword(screen, "gamma", 10);
        gta2_port_reg_set_dword(screen, "do_play_movie", 0);
    }

    gta2_port_reg_set_dword("hklm\\software\\freeloader.com\\gta2", "cityinstalled", 2);

    gta2_port_reg_set_dword(hkcuSound, "sfxvolume", 100);
    gta2_port_reg_set_dword(hkcuSound, "cdvolume", 80);
    gta2_port_reg_set_dword(hkcuSound, "3dsound", 0);
    gta2_port_reg_set_dword(hkcuSound, "do_audio", 1);

    gta2_port_reg_set_string(hkcuOption, "language", "e");

    // Default keyboard bindings (DIK scan codes)
    gta2_port_reg_set_dword(hkcuControl, "0", 0xC8); // Up
    gta2_port_reg_set_dword(hkcuControl, "1", 0xD0); // Down
    gta2_port_reg_set_dword(hkcuControl, "2", 0xCB); // Left
    gta2_port_reg_set_dword(hkcuControl, "3", 0xCD); // Right
    gta2_port_reg_set_dword(hkcuControl, "4", 0x1D); // Attack (LControl)
    gta2_port_reg_set_dword(hkcuControl, "5", 0x1C); // Enter/Exit (Enter)
    gta2_port_reg_set_dword(hkcuControl, "6", 0x39); // Handbrake/Jump (Space)
    gta2_port_reg_set_dword(hkcuControl, "7", 0x2C); // Prev weapon (Z)
    gta2_port_reg_set_dword(hkcuControl, "8", 0x2D); // Next weapon (X)
    gta2_port_reg_set_dword(hkcuControl, "9", 0x0F); // Special (Tab)
    gta2_port_reg_set_dword(hkcuControl, "10", 0x2A); // Special 2 (LShift)
}

jint Start(JNIEnv* env, jobject, jstring jGameDir)
{
    if (gEngineStarted)
    {
        PortControls::ResendControlMode();
        gta2_audio_set_paused(0);
        return 0;
    }

    const std::string gameDir = Jni::ToString(env, jGameDir);
    if (chdir(gameDir.c_str()) != 0)
    {
        LOGE("chdir failed for %s", gameDir.c_str());
        return -1;
    }

    gta2_audio_init();
    SeedDefaultRegistry();
    Gta2Port_StaticInit();

    static char cmd[64] = "";
    const int r = WinMain_5E53F0(reinterpret_cast<HINSTANCE>(0x400000), nullptr, cmd, SW_SHOWNORMAL);
    if (r != kRunning)
    {
        LOGE("WinMain_5E53F0 exited early with %d", r);
        gExited = true;
        return r;
    }

    gEngineStarted = true;
    gExited = false;
    LOGI("GTA2 native engine started in %s", gameDir.c_str());
    return 0;
}

void SurfaceCreated(JNIEnv*, jobject)
{
    PortControls::ResendControlMode();
    gta2_gl_init();
}

void SurfaceChanged(JNIEnv*, jobject, jint w, jint h)
{
    gta2_gl_resize(w, h);
}

GameScreen ShownScreen()
{
    return bDoFrontEnd_626B68 ? GameScreen::Menus : GameScreen::Play;
}

// When the last played refresh started and ended; none after a pause, the menus or a start.
struct RefreshTimes
{
    double startMs;
    double endMs;
};
std::optional<RefreshTimes> gLastRefresh;

// A played refresh that came late: how long since the previous one started, how much of that was this refresh's
// own work (logic and draw), and how much passed outside it (swap, queued GL-thread work, the thread descheduled).
void LogIfHitch(const RefreshTimes& last, const RefreshTimes& now, unsigned steps)
{
    const double gapMs = now.startMs - last.startMs;
    if (gapMs <= kHitchMs)
    {
        return;
    }
    __android_log_print(ANDROID_LOG_INFO, "GTA2_HITCH", "gap=%.1fms work=%.1fms outside=%.1fms steps=%u", gapMs,
                        now.endMs - now.startMs, now.startMs - last.endMs, steps);
}

// One refresh of the game: the loop runs until it shows a frame (the frontend may need a few slices for one),
// or the last frame is shown again. Returns the GameScreen shown.
jint DrawFrame(JNIEnv* env, jobject)
{
    if (!gEngineStarted || gPaused || gExited)
    {
        gLastRefresh.reset();
        gta2_gl_re_present();
        return static_cast<jint>(ShownScreen());
    }
    const double startMs = gta2_port_now_ms();
    const unsigned stepsBefore = gta2_interp_total_steps();
    PortControls::BeforeFrame();
    if (gGame_0x40_67E008)
    {
        Gta2Port_SetFrameLayout(gta2_port_get_view_width(), 0);
    }
    const uint32_t before = gta2_port_present_count();
    int r = Gta2Port_RunLoopSlice();
    for (int slices = 1; r == kLoopContinues && bDoFrontEnd_626B68 && gta2_port_present_count() == before &&
                         slices < kMaxFrontendSlices;
         ++slices)
    {
        r = Gta2Port_RunLoopSlice();
    }
    PortControls::AfterFrame(env);
    PortDualScreen::AfterFrame(env);
    if (gta2_port_present_count() == before)
    {
        gta2_gl_re_present();
    }
    if (r != kLoopContinues)
    {
        LOGI("Gta2Port_RunLoopSlice exited with %d", r);
        gExited = true;
    }
    const GameScreen shown = ShownScreen();
    const RefreshTimes now{startMs, gta2_port_now_ms()};
    if (shown == GameScreen::Play && gLastRefresh)
    {
        LogIfHitch(*gLastRefresh, now, gta2_interp_total_steps() - stepsBefore);
    }
    gLastRefresh = shown == GameScreen::Play ? std::optional{now} : std::nullopt;
    return static_cast<jint>(shown);
}

void SetPausedNative(JNIEnv*, jobject, jboolean paused)
{
    PortGame::SetPaused(paused != 0);
}

void Shutdown(JNIEnv*, jobject)
{
    gta2_audio_shutdown();
    gta2_gl_shutdown();
}
} // namespace

namespace PortGame
{
bool IsStarted()
{
    return gEngineStarted;
}

void SetPaused(bool paused)
{
    if (gPaused && !paused && gEngineStarted)
    {
        ResetFrameTimer_4DA830();
    }
    gPaused = paused;
    if (gEngineStarted)
    {
        gta2_audio_set_paused(paused ? 1 : 0);
    }
}

bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"start", "(Ljava/lang/String;)I", reinterpret_cast<void*>(Start)},
        {"surfaceCreated", "()V", reinterpret_cast<void*>(SurfaceCreated)},
        {"surfaceChanged", "(II)V", reinterpret_cast<void*>(SurfaceChanged)},
        {"drawFrame", "()I", reinterpret_cast<void*>(DrawFrame)},
        {"setPaused", "(Z)V", reinterpret_cast<void*>(SetPausedNative)},
        {"shutdown", "()V", reinterpret_cast<void*>(Shutdown)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/game/GameNative", kMethods);
}
} // namespace PortGame
