// Engine lifecycle: start, GL surface, one engine slice per frame, pause and shutdown.
#include <android/native_window_jni.h>
#include <expected>
#include <jni.h>
#include <cstdint>
#include <unistd.h>
#include <windows.h>

#include <optional>
#include <string>
#include <variant>

#include "Game.hpp"
#include "android/natives.h"
#include "common/log.h"
#include "rendering/view.h"
#include "winmain.hpp"
#include "android/common/jni_registry.h"

#include <array>
#include <cstddef>
#include "common/normalise_path.h"
#include "common/overloaded.h"
#include "common/port_api.h"
#include "controls/controls.h"
#include "game/game.h"
#include "android/game/game_thread.h"
#include "game/win_main.h"
#include "interpolation/interpolation.h"
#include "rendering/rendering.h"
#include "settings/settings.h"
#include "sound/sound.h"

// NOLINTBEGIN(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg): a template would lose -Wformat
#define LOGI(...) PortLog::Print(PortLog::Level::Info, "GTA2_JNI", __VA_ARGS__)
#define LOGE(...) PortLog::Print(PortLog::Level::Error, "GTA2_JNI", __VA_ARGS__)
// NOLINTEND(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg)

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

// The app's side: in front, or paused (in the background, or a dialog over the game).
enum class Activity : uint8_t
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

constexpr auto WithActivity(const Engine& engine, Activity activity) -> Engine
{
    return std::visit(
        Overloaded{
            [&](NotStarted) -> Engine { return NotStarted{activity}; },
            [&](StartFailed failed) -> Engine { return StartFailed{.error = failed.error, .activity = activity}; },
            [&](Running) -> Engine { return Running{activity}; },
            [](Exited exited) -> Engine { return exited; },
        },
        engine);
}

// After a start was tried from NotStarted or StartFailed. Running and Exited never try to start (StartEngine).
constexpr auto AfterStart(const Engine& engine, const StartResult& started) -> Engine
{
    const auto next = [&](Activity activity) -> Engine {
        return started ? Engine{Running{activity}}
                       : Engine{StartFailed{.error = started.error(), .activity = activity}};
    };
    return std::visit(Overloaded{
                          [&](NotStarted n) { return next(n.activity); },
                          [&](StartFailed failed) { return next(failed.activity); },
                          [](Running r) -> Engine { return r; },
                          [](Exited exited) -> Engine { return exited; },
                      },
                      engine);
}

constexpr auto AfterLoop(const Engine& engine, LoopStatus status) -> Engine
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
constexpr auto HasGame(const Engine& engine) -> bool
{
    return std::holds_alternative<Running>(engine) || std::holds_alternative<Exited>(engine);
}

constexpr auto IsRunningWith(const Engine& engine, Activity activity) -> bool
{
    const auto* running = std::get_if<Running>(&engine);
    return running != nullptr && running->activity == activity;
}

static_assert(IsRunningWith(AfterStart(NotStarted{Activity::Paused}, StartResult{}), Activity::Paused));
static_assert(!HasGame(AfterStart(NotStarted{Activity::Active}, std::unexpected(StartError::NoGameDir))));
static_assert(IsRunningWith(WithActivity(Running{Activity::Paused}, Activity::Active), Activity::Active));
static_assert(IsRunningWith(AfterStart(WithActivity(StartFailed{.error = StartError::NoGameDir,
                                                                .activity = Activity::Active},
                                                    Activity::Paused),
                                       StartResult{}),
                            Activity::Paused));
static_assert(std::holds_alternative<Exited>(WithActivity(AfterLoop(Running{Activity::Active}, LoopStatus::Ended),
                                                          Activity::Paused)));

struct SliceOutcome
{
    LoopStatus status;
    GameScreen shown;
    bool presented; // a frame reached the screen since the refresh began
    int slices;     // run so far this refresh
};

constexpr auto NeedsAnotherSlice(const SliceOutcome& outcome) -> bool
{
    return outcome.status == LoopStatus::Running && outcome.shown == GameScreen::Menus && !outcome.presented &&
           outcome.slices < kMaxFrontendSlices;
}

static_assert(NeedsAnotherSlice(
    {.status = LoopStatus::Running, .shown = GameScreen::Menus, .presented = false, .slices = kMaxFrontendSlices - 1}));
static_assert(!NeedsAnotherSlice(
    {.status = LoopStatus::Running, .shown = GameScreen::Menus, .presented = false, .slices = kMaxFrontendSlices}));
static_assert(
    !NeedsAnotherSlice({.status = LoopStatus::Running, .shown = GameScreen::Play, .presented = false, .slices = 1}));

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

constexpr auto FindHitch(const RefreshTimes& last, const RefreshTimes& now) -> std::optional<Hitch>
{
    const double gapMs = now.startMs - last.startMs;
    if (gapMs <= kHitchMs)
    {
        return std::nullopt;
    }
    return Hitch{.gapMs = gapMs, .workMs = now.endMs - now.startMs, .outsideMs = now.startMs - last.endMs};
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(!FindHitch({.startMs = 0.0, .endMs = 5.0}, {.startMs = kHitchMs, .endMs = kHitchMs + 5.0}));
static_assert(FindHitch({.startMs = 0.0, .endMs = 5.0}, {.startMs = 30.0, .endMs = 35.0})->outsideMs == 25.0);
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

Engine gEngine = NotStarted{Activity::Active};
// The last played refresh; none after a pause, the menus or a start.
std::optional<RefreshTimes> gLastRefresh;

auto ShownScreen() -> GameScreen
{
    return bDoFrontEnd_626B68 ? GameScreen::Menus : GameScreen::Play;
}

auto BootGame(const std::string& gameDir) -> StartResult
{
    if (chdir(gameDir.c_str()) != 0)
    {
        LOGE("chdir failed for %s", gameDir.c_str());
        return std::unexpected(StartError::NoGameDir);
    }

    PortAudio::Init();
    PortSettings::SeedRegistryDefaults();

    // Writable: ParseCommandLine_4DA320 upper-cases it in place. The instance handle only reaches the port's own Win32,
    // DirectInput and video functions, which ignore it; 0x400000 is GTA2.exe's image base, never null.
    constexpr size_t kCommandLineChars = 64;
    constexpr uintptr_t kImageBase = 0x400000;
    static std::array<char, kCommandLineChars> cmd{};
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr): a Win32 HINSTANCE
    const int r = WinMain_5E53F0(reinterpret_cast<HINSTANCE>(kImageBase), nullptr, cmd.data(), SW_SHOWNORMAL);
    if (r != kGta2PortWinMainRunning)
    {
        LOGE("WinMain_5E53F0 exited early with %d", r);
        return std::unexpected(StartError::GameExitedEarly);
    }
    LOGI("GTA2 native engine started in %s", gameDir.c_str());
    return {};
}

// The natives hand each call over to the game's thread (game_thread.h).
void Start(JNIEnv* env, jobject /*unused*/, jstring jGameDir, jstring jMediaDir, jobject activity)
{
    const std::string mediaDir = Jni::ToString(env, jMediaDir);
    const std::optional<MediaDir> media = MediaDir::Parse(mediaDir);
    GTA2_ASSERT(media.has_value(), "media folder not absolute or too long: %s", mediaDir.c_str());
    SetMediaDir(*media);
    GameThread::Start(env, activity, Jni::ToString(env, jGameDir));
}

void SurfaceCreated(JNIEnv* env, jobject /*unused*/, jobject surface)
{
    GameThread::SetWindow(ANativeWindow_fromSurface(env, surface));
}

void SurfaceChanged(JNIEnv* /*unused*/, jobject /*unused*/, jint w, jint h)
{
    GameThread::Resize(w, h);
}

void SurfaceDestroyed(JNIEnv* /*unused*/, jobject /*unused*/)
{
    GameThread::ClearWindow();
}

void WakeForTasks(JNIEnv* /*unused*/, jobject /*unused*/)
{
    GameThread::WakeForTasks();
}

void SetFrameCapUncapped(JNIEnv* /*unused*/, jobject /*unused*/)
{
    GameThread::SetFrameCap(GameThread::Uncapped{});
}

void SetFrameCapFps(JNIEnv* /*unused*/, jobject /*unused*/, jint fps)
{
    const std::optional<GameThread::Fps> cap = GameThread::Fps::Of(fps);
    GTA2_ASSERT(cap.has_value(), "frame cap not positive: %d", fps);
    GameThread::SetFrameCap(*cap);
}

// Posted to the game's thread (GameThread.post).
void PauseNative(JNIEnv* /*unused*/, jobject /*unused*/)
{
    PortGame::Pause();
}

void ResumeNative(JNIEnv* /*unused*/, jobject /*unused*/)
{
    PortGame::Resume();
}

void ShutdownNative(JNIEnv* /*unused*/, jobject /*unused*/)
{
    GameThread::Stop();
}
} // namespace

namespace PortGame
{
void OnGlContext()
{
    PortControls::ResendControlMode();
    PortRendering::InitGl();
}

void OnResize(int width, int height)
{
    PortRendering::Resize(width, height);
}

auto StartEngine(const std::string& gameDir) -> std::expected<void, StartError>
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
    PortRendering::ShutdownGl();
}

auto Refresh(JNIEnv* env) -> GameScreen
{
    if (!IsRunningWith(gEngine, Activity::Active))
    {
        gLastRefresh.reset();
        PortRendering::RePresent();
        return ShownScreen();
    }
    const double startMs = gta2_port_now_ms();
    const unsigned stepsBefore = gta2_interp_total_steps();
    PortControls::BeforeFrame();
    PortAudio::Pump();
    if (gGame_0x40_67E008 != nullptr)
    {
        PortRendering::SetFrameLayout(PortView::Width(), 0);
    }
    const uint32_t before = PortRendering::PresentCount();
    const auto runSlice = [&](int slices) {
        const LoopStatus status = Gta2Port_RunLoopSlice();
        return SliceOutcome{.status = status,
                            .shown = ShownScreen(),
                            .presented = PortRendering::PresentCount() != before,
                            .slices = slices};
    };
    SliceOutcome outcome = runSlice(1);
    while (NeedsAnotherSlice(outcome))
    {
        outcome = runSlice(outcome.slices + 1);
    }
    PortControls::AfterFrame(env);
    PortDualScreen::AfterFrame(env);
    if (PortRendering::PresentCount() == before)
    {
        PortRendering::RePresent();
    }
    if (outcome.status == LoopStatus::Ended)
    {
        LOGI("the game's loop ended");
    }
    gEngine = AfterLoop(gEngine, outcome.status);
    const GameScreen shown = ShownScreen();
    const RefreshTimes now{.startMs = startMs, .endMs = gta2_port_now_ms()};
    if (shown == GameScreen::Play && gLastRefresh)
    {
        if (const std::optional<Hitch> hitch = FindHitch(*gLastRefresh, now))
        {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the Android log is printf-style
            PortLog::Print(PortLog::Level::Info, "GTA2_HITCH", "gap=%.1fms work=%.1fms outside=%.1fms steps=%u",
                           hitch->gapMs, hitch->workMs, hitch->outsideMs, gta2_interp_total_steps() - stepsBefore);
        }
    }
    gLastRefresh = shown == GameScreen::Play ? std::optional{now} : std::nullopt;
    return shown;
}

auto IsStarted() -> bool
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

auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("start", "(Ljava/lang/String;Ljava/lang/String;Landroid/app/Activity;)V", Start),
        Jni::Native("surfaceCreated", "(Landroid/view/Surface;)V", SurfaceCreated),
        Jni::Native("surfaceChanged", "(II)V", SurfaceChanged),
        Jni::Native("surfaceDestroyed", "()V", SurfaceDestroyed),
        Jni::Native("wakeForTasks", "()V", WakeForTasks),
        Jni::Native("setFrameCapUncapped", "()V", SetFrameCapUncapped),
        Jni::Native("setFrameCapFps", "(I)V", SetFrameCapFps),
        Jni::Native("pause", "()V", PauseNative),
        Jni::Native("resume", "()V", ResumeNative),
        Jni::Native("shutdown", "()V", ShutdownNative),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/game/GameNative", kMethods);
}
} // namespace PortGame
