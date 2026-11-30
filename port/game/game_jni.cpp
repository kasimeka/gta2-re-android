// Engine lifecycle: start, GL surface, one engine slice per frame, pause and shutdown.
#include <android/log.h>
#include <android/native_window_jni.h>
#include <unistd.h>
#include <windows.h>

#include <optional>
#include <string>
#include <variant>

#include "Game.hpp"
#include "winmain.hpp"
#include "common/jni_registry.h"
#include "common/overloaded.h"
#include "common/port_api.h"
#include "controls/controls.h"
#include "game/game.h"
#include "game/game_thread.h"
#include "game/win_main.h"
#include "rendering/frame.h"
#include "rendering/gl_renderer.h"
#include "rendering/interpolation.h"
#include "settings/settings.h"
#include "sound/audio.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_JNI", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_JNI", __VA_ARGS__)

int __stdcall WinMain_5E53F0(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd);
extern "C" void Gta2Port_StaticInit();

namespace PortDualScreen { void AfterFrame(JNIEnv* env); }

extern bool bDoFrontEnd_626B68;

namespace
{
using PortGame::GameScreen;
using PortGame::StartError;
using LoopStatus = Gta2PortLoopStatus;
using StartResult = std::expected<void, StartError>;

// The frontend updates on one call and draws on the next; by its fourth call after an update it always draws
// (updates_since_render == 3), so this many slices bring every due frontend frame to the screen in one refresh.
constexpr int kMaxFrontendSlices = 4;
// A refresh slower than this during play is logged (GTA2_HITCH): two frames at 120 Hz, one and a half at 60.
constexpr double kHitchMs = 25.0;

// ---- core: lifecycle ----

// The app's side: in front, or paused (in the background, or a dialog over the game).
enum class Activity
{
    Active,
    Paused,
};
// A pause before a start (or a retry after a failed one) carries into it.
struct NotStarted
{
    Activity activity;
};
struct StartFailed
{
    StartError error;
    Activity activity;
};
struct Running
{
    Activity activity;
};
// The game's loop ended; its objects and sound stay until the thread ends.
struct Exited
{
};
using Engine = std::variant<NotStarted, StartFailed, Running, Exited>;

constexpr Engine WithActivity(const Engine& engine, Activity activity)
{
    return std::visit(Overloaded{
                          [&](NotStarted) -> Engine { return NotStarted{activity}; },
                          [&](StartFailed s) -> Engine { return StartFailed{s.error, activity}; },
                          [&](Running) -> Engine { return Running{activity}; },
                          [](Exited e) -> Engine { return e; },
                      },
                      engine);
}

// After a start was tried from NotStarted or StartFailed. Running and Exited never try to start (StartEngine).
constexpr Engine AfterStart(const Engine& engine, const StartResult& started)
{
    const auto next = [&](Activity activity) -> Engine {
        return started ? Engine{Running{activity}} : Engine{StartFailed{started.error(), activity}};
    };
    return std::visit(Overloaded{
                          [&](NotStarted n) { return next(n.activity); },
                          [&](StartFailed s) { return next(s.activity); },
                          [](Running r) -> Engine { return r; },
                          [](Exited e) -> Engine { return e; },
                      },
                      engine);
}

constexpr Engine AfterLoop(const Engine& engine, LoopStatus status)
{
    switch (status)
    {
    case LoopStatus::Running:
        return engine;
    case LoopStatus::Ended:
        return Exited{};
    }
    return engine;
}

// The game's objects and sound exist.
constexpr bool HasGame(const Engine& engine)
{
    return std::holds_alternative<Running>(engine) || std::holds_alternative<Exited>(engine);
}

constexpr bool IsRunningWith(const Engine& engine, Activity activity)
{
    const auto* running = std::get_if<Running>(&engine);
    return running != nullptr && running->activity == activity;
}

static_assert(IsRunningWith(AfterStart(NotStarted{Activity::Paused}, StartResult{}), Activity::Paused));
static_assert(!HasGame(AfterStart(NotStarted{Activity::Active}, std::unexpected(StartError::NoGameDir))));
static_assert(IsRunningWith(WithActivity(Running{Activity::Paused}, Activity::Active), Activity::Active));
static_assert(IsRunningWith(
    AfterStart(WithActivity(StartFailed{StartError::NoGameDir, Activity::Active}, Activity::Paused), StartResult{}),
    Activity::Paused));
static_assert(std::holds_alternative<Exited>(WithActivity(AfterLoop(Running{Activity::Active}, LoopStatus::Ended),
                                                          Activity::Paused)));

// ---- core: one refresh ----

struct SliceOutcome
{
    LoopStatus status;
    GameScreen shown;
    bool presented; // a frame reached the screen since the refresh began
    int slices;     // run so far this refresh
};

constexpr bool NeedsAnotherSlice(const SliceOutcome& o)
{
    return o.status == LoopStatus::Running && o.shown == GameScreen::Menus && !o.presented &&
           o.slices < kMaxFrontendSlices;
}

static_assert(NeedsAnotherSlice({LoopStatus::Running, GameScreen::Menus, false, kMaxFrontendSlices - 1}));
static_assert(!NeedsAnotherSlice({LoopStatus::Running, GameScreen::Menus, false, kMaxFrontendSlices}));
static_assert(!NeedsAnotherSlice({LoopStatus::Running, GameScreen::Play, false, 1}));

// When a played refresh started and ended.
struct RefreshTimes
{
    double startMs;
    double endMs;
};

// A played refresh that came late: how long since the previous one started, how much of that was this refresh's
// own work (logic and draw), and how much passed outside it (swap, queued GL-thread work, the thread descheduled).
struct Hitch
{
    double gapMs;
    double workMs;
    double outsideMs;
};

constexpr std::optional<Hitch> FindHitch(const RefreshTimes& last, const RefreshTimes& now)
{
    const double gapMs = now.startMs - last.startMs;
    if (gapMs <= kHitchMs)
    {
        return std::nullopt;
    }
    return Hitch{gapMs, now.endMs - now.startMs, now.startMs - last.endMs};
}

static_assert(!FindHitch({0.0, 5.0}, {kHitchMs, kHitchMs + 5.0}));
static_assert(FindHitch({0.0, 5.0}, {30.0, 35.0})->outsideMs == 25.0);

// ---- shell ----

Engine gEngine = NotStarted{Activity::Active};
// The last played refresh; none after a pause, the menus or a start.
std::optional<RefreshTimes> gLastRefresh;

GameScreen ShownScreen()
{
    return bDoFrontEnd_626B68 ? GameScreen::Menus : GameScreen::Play;
}

StartResult BootGame(const std::string& gameDir)
{
    if (chdir(gameDir.c_str()) != 0)
    {
        LOGE("chdir failed for %s", gameDir.c_str());
        return std::unexpected(StartError::NoGameDir);
    }

    PortAudio::Init();
    PortSettings::SeedRegistryDefaults();
    Gta2Port_StaticInit();

    static char cmd[64] = "";
    const int r = WinMain_5E53F0(reinterpret_cast<HINSTANCE>(0x400000), nullptr, cmd, SW_SHOWNORMAL);
    if (r != kGta2PortWinMainRunning)
    {
        LOGE("WinMain_5E53F0 exited early with %d", r);
        return std::unexpected(StartError::GameExitedEarly);
    }
    LOGI("GTA2 native engine started in %s", gameDir.c_str());
    return {};
}

// ---- natives: hand over to the game's thread (game_thread.h) ----

void Start(JNIEnv* env, jobject, jstring jGameDir, jobject activity)
{
    GameThread::Start(env, activity, Jni::ToString(env, jGameDir));
}

void SurfaceCreated(JNIEnv* env, jobject, jobject surface)
{
    GameThread::SetWindow(ANativeWindow_fromSurface(env, surface));
}

void SurfaceChanged(JNIEnv*, jobject, jint w, jint h)
{
    GameThread::Resize(w, h);
}

void SurfaceDestroyed(JNIEnv*, jobject)
{
    GameThread::ClearWindow();
}

void WakeForTasks(JNIEnv*, jobject)
{
    GameThread::WakeForTasks();
}

void SetFrameCapUncapped(JNIEnv*, jobject)
{
    GameThread::SetFrameCap(GameThread::Uncapped{});
}

void SetFrameCapFps(JNIEnv*, jobject, jint fps)
{
    const std::optional<GameThread::Fps> cap = GameThread::Fps::Of(fps);
    GTA2_ASSERT(cap.has_value(), "frame cap not positive: %d", fps);
    GameThread::SetFrameCap(*cap);
}

// Posted to the game's thread (GameThread.post).
void PauseNative(JNIEnv*, jobject)
{
    PortGame::Pause();
}

void ResumeNative(JNIEnv*, jobject)
{
    PortGame::Resume();
}

void ShutdownNative(JNIEnv*, jobject)
{
    GameThread::Stop();
}
} // namespace

namespace PortGame
{
void OnGlContext()
{
    PortControls::ResendControlMode();
    gta2_gl_init();
}

void OnResize(int width, int height)
{
    gta2_gl_resize(width, height);
}

std::expected<void, StartError> StartEngine(const std::string& gameDir)
{
    if (HasGame(gEngine))
    {
        PortControls::ResendControlMode();
        PortAudio::Resume();
        return {};
    }
    const StartResult started = BootGame(gameDir);
    gEngine = AfterStart(gEngine, started);
    return started;
}

void Shutdown()
{
    PortAudio::Shutdown();
    gta2_gl_shutdown();
}

GameScreen Refresh(JNIEnv* env)
{
    if (!IsRunningWith(gEngine, Activity::Active))
    {
        gLastRefresh.reset();
        gta2_frame_re_present();
        return ShownScreen();
    }
    const double startMs = gta2_port_now_ms();
    const unsigned stepsBefore = gta2_interp_total_steps();
    PortControls::BeforeFrame();
    PortAudio::Pump();
    if (gGame_0x40_67E008)
    {
        Gta2Port_SetFrameLayout(PortView::Width(), 0);
    }
    const uint32_t before = gta2_port_present_count();
    const auto runSlice = [&](int slices) {
        const LoopStatus status = Gta2Port_RunLoopSlice();
        return SliceOutcome{status, ShownScreen(), gta2_port_present_count() != before, slices};
    };
    SliceOutcome outcome = runSlice(1);
    while (NeedsAnotherSlice(outcome))
    {
        outcome = runSlice(outcome.slices + 1);
    }
    PortControls::AfterFrame(env);
    PortDualScreen::AfterFrame(env);
    if (gta2_port_present_count() == before)
    {
        gta2_frame_re_present();
    }
    if (outcome.status == LoopStatus::Ended)
    {
        LOGI("the game's loop ended");
    }
    gEngine = AfterLoop(gEngine, outcome.status);
    const GameScreen shown = ShownScreen();
    const RefreshTimes now{startMs, gta2_port_now_ms()};
    if (shown == GameScreen::Play && gLastRefresh)
    {
        if (const std::optional<Hitch> hitch = FindHitch(*gLastRefresh, now))
        {
            __android_log_print(ANDROID_LOG_INFO, "GTA2_HITCH", "gap=%.1fms work=%.1fms outside=%.1fms steps=%u",
                                hitch->gapMs, hitch->workMs, hitch->outsideMs,
                                gta2_interp_total_steps() - stepsBefore);
        }
    }
    gLastRefresh = shown == GameScreen::Play ? std::optional{now} : std::nullopt;
    return shown;
}

bool IsStarted()
{
    return HasGame(gEngine);
}

void Pause()
{
    gEngine = WithActivity(gEngine, Activity::Paused);
    gLastRefresh.reset();
    if (HasGame(gEngine))
    {
        PortAudio::Pause();
    }
}

void Resume()
{
    if (IsRunningWith(gEngine, Activity::Paused))
    {
        ResetFrameTimer_4DA830();
    }
    gEngine = WithActivity(gEngine, Activity::Active);
    gLastRefresh.reset(); // the time away is not a late refresh
    if (HasGame(gEngine))
    {
        PortAudio::Resume();
    }
}

bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"start", "(Ljava/lang/String;Landroid/app/Activity;)V", reinterpret_cast<void*>(Start)},
        {"surfaceCreated", "(Landroid/view/Surface;)V", reinterpret_cast<void*>(SurfaceCreated)},
        {"surfaceChanged", "(II)V", reinterpret_cast<void*>(SurfaceChanged)},
        {"surfaceDestroyed", "()V", reinterpret_cast<void*>(SurfaceDestroyed)},
        {"wakeForTasks", "()V", reinterpret_cast<void*>(WakeForTasks)},
        {"setFrameCapUncapped", "()V", reinterpret_cast<void*>(SetFrameCapUncapped)},
        {"setFrameCapFps", "(I)V", reinterpret_cast<void*>(SetFrameCapFps)},
        {"pause", "()V", reinterpret_cast<void*>(PauseNative)},
        {"resume", "()V", reinterpret_cast<void*>(ResumeNative)},
        {"shutdown", "()V", reinterpret_cast<void*>(ShutdownNative)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/game/GameNative", kMethods);
}
} // namespace PortGame
