// The game's thread (see game_thread.h).
#include "game/game_thread.h"
#include "common/gta2_assert.h"
#include "common/jni_registry.h"
#include "common/overloaded.h"
#include "common/port_api.h"
#include "game/game.h"
#include "game/win_main.h"
#if GTA2_ALLOC_CHECK
#include "common/alloc_check.h"

#include <cinttypes>
#endif

#include <EGL/egl.h>
#include <EGL/eglplatform.h>
#include <android/log.h>
#include <android/native_window.h>
#include <string>
#include <jni.h>
#include <swappy/swappyGL.h>
#include <swappy/swappyGL_extra.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <expected>
#include <mutex>
#include <optional>
#include <span>
#include <swappy/swappy_common.h>
#include <thread>
#include <variant>

// NOLINTBEGIN(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg): a template would lose -Wformat
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_GAME", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_GAME", __VA_ARGS__)
// NOLINTEND(cppcoreguidelines-macro-usage,cppcoreguidelines-pro-type-vararg)

namespace
{
using GameThread::FrameCap;

constexpr const char* kGameNative = "com/gta2/android/game/GameNative";
// Window events waiting for the thread at most; a surface change sends two or three.
constexpr size_t kMaxEvents = 16;
// A presentation time further ahead than this is not believed (a stall, a mismatch): the frame is drawn for now.
constexpr double kMaxAheadMs = 100.0;
// A GTA2_PACE line every this many refreshes.
constexpr unsigned kPaceLogEvery = 600;
// Refresh rates the display offers, at most.
constexpr int kMaxRefreshRates = 16;
#if GTA2_ALLOC_CHECK
// Allocation check (common/alloc_check.h): refreshes in play, counted from the one that loads the level, that may
// still allocate; every later refresh in play must allocate nothing.
constexpr uint64_t kAllocWarmupRefreshes = 240;
#endif

// What the UI thread hands over.
struct SetWindowEvent
{
    ANativeWindow* window; // a reference the thread now owns
};
struct ResizeEvent
{
    int width;
    int height;
};
struct ClearWindowEvent
{
    unsigned ticket; // ClearWindow waits until the thread has handled this one
};
using Event = std::variant<SetWindowEvent, ResizeEvent, ClearWindowEvent>;

// Under gMu.
struct Inbox
{
    std::array<Event, kMaxEvents> events{};
    size_t eventCount = 0;
    bool tasks = false;
    bool stop = false;
    std::optional<FrameCap> capChange; // a new cap not yet applied
    unsigned nextTicket = 0;
    unsigned clearedTicket = 0;
};

std::mutex gMu;
std::condition_variable gWake;
std::condition_variable gCleared;
Inbox gInbox;
std::string gGameDir; // set before the thread starts, then read only by it

// UI thread only.
std::optional<std::thread> gThread;

jclass gGameNative = nullptr;
jmethodID gRunTasks = nullptr;
jmethodID gOnEngineStarted = nullptr;
jmethodID gOnScreenShown = nullptr;

// When Swappy means to show the frame being drawn (its startFrame callback), CLOCK_MONOTONIC nanoseconds.
std::atomic<int64_t> gPresentNs{0};
std::atomic<bool> gHavePresent{false};

// Swappy names the argument desiredPresentationTimeMillis, but 2.1 passes nanoseconds.
void OnStartFrame(void* /*unused*/, int /*unused*/, int64_t desiredPresentationTimeNs)
{
    gPresentNs.store(desiredPresentationTimeNs, std::memory_order_relaxed);
    gHavePresent.store(true, std::memory_order_release);
}

constexpr double kNsPerMs = 1e6;

// None until Swappy reported a frame.
auto PresentMs() -> std::optional<double>
{
    if (!gHavePresent.load(std::memory_order_acquire))
    {
        return std::nullopt;
    }
    return static_cast<double>(gPresentNs.load(std::memory_order_relaxed)) / kNsPerMs;
}

const SwappyTracer kTracer{nullptr, nullptr, nullptr, nullptr, OnStartFrame, nullptr, nullptr};

void Post(const Event& event)
{
    {
        const std::lock_guard<std::mutex> lock(gMu);
        GTA2_ASSERT(gInbox.eventCount < kMaxEvents, "window events overflowed kMaxEvents");
        gInbox.events[gInbox.eventCount++] = event;
    }
    gWake.notify_one();
}

constexpr uint64_t kNsPerSecond = 1'000'000'000;

// The shortest time between frames a cap allows, given the display's refresh periods (shortest first).
constexpr auto SwapIntervalNs(const FrameCap& cap, uint64_t shortestRefreshNs) -> uint64_t
{
    return std::visit(Overloaded{
                          [&](GameThread::Uncapped) { return shortestRefreshNs; },
                          [](GameThread::Fps fps) { return kNsPerSecond / static_cast<uint64_t>(fps.Value()); },
                      },
                      cap);
}

// The refresh periods the display offers, as Swappy reports them.
class RefreshPeriods
{
  public:
    using Array = std::array<uint64_t, kMaxRefreshRates>;
    // reported is what Swappy returned: how many it wrote, or a negative error.
    constexpr RefreshPeriods(const Array& periodsNs, int reported)
        : ns_(periodsNs), count_(static_cast<size_t>(std::clamp(reported, 0, kMaxRefreshRates)))
    {
    }
    [[nodiscard]] constexpr auto All() const -> std::span<const uint64_t>
    {
        return std::span{ns_}.first(count_);
    }

  private:
    Array ns_;
    size_t count_;
};

constexpr auto Shortest(const RefreshPeriods& periods) -> std::optional<uint64_t>
{
    const std::span<const uint64_t> all = periods.All();
    return all.empty() ? std::nullopt : std::optional{*std::ranges::min_element(all)};
}

// When the frame being drawn will be shown, in ms: Swappy's presentation time when it is believable, else now.
constexpr auto FrameTimeMs(double nowMs, std::optional<double> presentMs) -> uint32_t
{
    const bool believable = presentMs && *presentMs >= nowMs && *presentMs - nowMs <= kMaxAheadMs;
    return static_cast<uint32_t>(believable ? *presentMs : nowMs);
}

// NOLINTBEGIN(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers): test data
static_assert(FrameTimeMs(1000.0, std::nullopt) == 1000);
static_assert(FrameTimeMs(1000.0, 1016.0) == 1016);
static_assert(FrameTimeMs(1000.0, 1000.0 + kMaxAheadMs + 1.0) == 1000);
static_assert(FrameTimeMs(1000.0, 990.0) == 1000);
// NOLINTEND(readability-magic-numbers,cppcoreguidelines-avoid-magic-numbers)

#if GTA2_ALLOC_CHECK
// Refreshes shown in play in a row, the level loading in the first; none outside play.
auto NextPlayRefreshes(std::optional<uint64_t> played, PortGame::GameScreen screen) -> std::optional<uint64_t>
{
    switch (screen)
    {
    case PortGame::GameScreen::Play:
        return played.value_or(0) + 1;
    case PortGame::GameScreen::Menus:
        return std::nullopt;
    }
    return std::nullopt;
}

// During the warm-up every refresh that allocated is logged; after it one that allocates fails the check.
void CheckRefreshAllocations(std::optional<uint64_t> played, AllocCheck::Counts used)
{
    if (!played)
    {
        return;
    }
    if (*played <= kAllocWarmupRefreshes)
    {
        if (!AllocCheck::IsNone(used))
        {
            LOGI("GTA2_ALLOC warm-up refresh %" PRIu64 ": allocations=%" PRIu64 " frees=%" PRIu64, *played,
                 used.allocations, used.frees);
        }
        if (*played == kAllocWarmupRefreshes)
        {
            LOGI("GTA2_ALLOC warm-up over: refreshes in play that allocate are logged from here");
        }
        return;
    }
    // Logged, not asserted: upstream game logic allocates when it creates entities (a sound object per spawned car).
    if (!AllocCheck::IsNone(used))
    {
        LOGI("GTA2_ALLOC refresh %" PRIu64 " in play: allocations=%" PRIu64 " frees=%" PRIu64, *played,
             used.allocations, used.frees);
    }
}
#endif

struct Egl
{
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLConfig config = nullptr;
    EGLContext context = EGL_NO_CONTEXT;
    EGLSurface idle = EGL_NO_SURFACE; // current while there is no window: none with surfaceless contexts
    EGLint visual = 0;                // the config's window format
};

auto InitEgl() -> std::optional<Egl>
{
    Egl egl;
    egl.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (egl.display == EGL_NO_DISPLAY || (eglInitialize(egl.display, nullptr, nullptr) == 0U))
    {
        LOGE("eglInitialize failed: 0x%x", eglGetError());
        return std::nullopt;
    }
    // Opaque RGB888 without depth or stencil: the renderer uses neither.
    constexpr std::array<EGLint, 13> kAttribs = {EGL_RENDERABLE_TYPE,
                                                 EGL_OPENGL_ES3_BIT,
                                                 EGL_SURFACE_TYPE,
                                                 EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
                                                 EGL_RED_SIZE,
                                                 8,
                                                 EGL_GREEN_SIZE,
                                                 8,
                                                 EGL_BLUE_SIZE,
                                                 8,
                                                 EGL_DEPTH_SIZE,
                                                 0,
                                                 EGL_NONE};
    EGLint count = 0;
    if ((eglChooseConfig(egl.display, kAttribs.data(), &egl.config, 1, &count) == 0U) || count < 1)
    {
        LOGE("eglChooseConfig found nothing: 0x%x", eglGetError());
        return std::nullopt;
    }
    eglGetConfigAttrib(egl.display, egl.config, EGL_NATIVE_VISUAL_ID, &egl.visual);
    constexpr std::array<EGLint, 3> kContext = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    egl.context = eglCreateContext(egl.display, egl.config, EGL_NO_CONTEXT, kContext.data());
    if (egl.context == EGL_NO_CONTEXT)
    {
        LOGE("eglCreateContext failed: 0x%x", eglGetError());
        return std::nullopt;
    }
    const char* ext = eglQueryString(egl.display, EGL_EXTENSIONS);
    if ((ext == nullptr) || (std::strstr(ext, "EGL_KHR_surfaceless_context") == nullptr))
    {
        constexpr std::array<EGLint, 5> kPbuffer = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
        egl.idle = eglCreatePbufferSurface(egl.display, egl.config, kPbuffer.data());
    }
    return egl;
}

auto MakeIdle(const Egl& egl) -> bool
{
    return eglMakeCurrent(egl.display, egl.idle, egl.idle, egl.context) == EGL_TRUE;
}

void EndEgl(Egl& egl)
{
    eglMakeCurrent(egl.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (egl.idle != EGL_NO_SURFACE)
    {
        eglDestroySurface(egl.display, egl.idle);
    }
    eglDestroyContext(egl.display, egl.context);
    eglTerminate(egl.display);
}

// The window being drawn into.
struct Target
{
    ANativeWindow* window{};
    EGLSurface surface;
};

auto Attach(const Egl& egl, ANativeWindow* window) -> std::optional<Target>
{
    ANativeWindow_setBuffersGeometry(window, 0, 0, egl.visual);
    auto* const surface = eglCreateWindowSurface(egl.display, egl.config, window, nullptr);
    if (surface == EGL_NO_SURFACE || (eglMakeCurrent(egl.display, surface, surface, egl.context) == 0U))
    {
        LOGE("window surface failed: 0x%x", eglGetError());
        if (surface != EGL_NO_SURFACE)
        {
            eglDestroySurface(egl.display, surface);
        }
        ANativeWindow_release(window);
        return std::nullopt;
    }
    SwappyGL_setWindow(window);
    return Target{.window = window, .surface = surface};
}

void Detach(const Egl& egl, const Target& t)
{
    MakeIdle(egl);
    eglDestroySurface(egl.display, t.surface);
    ANativeWindow_release(t.window);
}

void CallStatic(JNIEnv* env, jmethodID method, jint arg)
{
    env->CallStaticVoidMethod(gGameNative, method, arg); // NOLINT(cppcoreguidelines-pro-type-vararg): JNI
    if (env->ExceptionCheck() != 0U)
    {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
}

void RunTasks(JNIEnv* env)
{
    env->CallStaticVoidMethod(gGameNative, gRunTasks); // NOLINT(cppcoreguidelines-pro-type-vararg): JNI
    if (env->ExceptionCheck() != 0U)
    {
        env->ExceptionDescribe();
        env->ExceptionClear();
    }
}

auto QueryRefreshPeriods() -> RefreshPeriods
{
    RefreshPeriods::Array periodsNs{};
    const int reported = SwappyGL_getSupportedRefreshPeriodsNS(periodsNs.data(), kMaxRefreshRates);
    return RefreshPeriods{periodsNs, reported};
}

auto ShortestRefreshNs(const RefreshPeriods& periods) -> uint64_t
{
    if (const std::optional<uint64_t> shortest = Shortest(periods))
    {
        return *shortest;
    }
    return SwappyGL_getRefreshPeriodNanos();
}

void Swap(const Egl& egl, const Target& t)
{
    if (!SwappyGL_isEnabled() || !SwappyGL_swap(egl.display, t.surface))
    {
        eglSwapBuffers(egl.display, t.surface);
    }
}

void LogPace(double refreshStartMs, const RefreshPeriods& periods)
{
    const double ahead = PresentMs().value_or(refreshStartMs) - refreshStartMs;
    constexpr size_t kMaxRatesText = 128;
    std::array<char, kMaxRatesText> rates{};
    size_t used = 0;
    const std::span<const uint64_t> all = periods.All();
    for (size_t i = 0; i < all.size() && used < rates.size(); ++i)
    {
        const std::span<char> rest = std::span(rates).subspan(used);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): printf-style, checked by -Wformat
        const int w = std::snprintf(rest.data(), rest.size(), "%s%.2f", (i != 0U) ? "," : "",
                                    static_cast<double>(all[i]) / kNsPerMs);
        used += static_cast<size_t>(std::max(w, 0));
    }
    LOGI("GTA2_PACE ahead=%.1fms interval=%.2fms refresh=%.2fms periods=[%s] swappy=%d", ahead,
         static_cast<double>(SwappyGL_getSwapIntervalNS()) / kNsPerMs,
         static_cast<double>(SwappyGL_getRefreshPeriodNanos()) / kNsPerMs, rates.data(), SwappyGL_isEnabled() ? 1 : 0);
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity): the game thread's one loop, each step a guarded call
void Run()
{
    JNIEnv* env = nullptr;
    JavaVMAttachArgs args{JNI_VERSION_1_6, "GTA2Game", nullptr};
    GTA2_ASSERT(Jni::Vm()->AttachCurrentThread(&env, &args) == JNI_OK, "attaching to the JVM failed");

    std::optional<Egl> egl = InitEgl();
    GTA2_ASSERT(egl.has_value() && MakeIdle(*egl), "no GL context");
    PortGame::OnGlContext();

    std::optional<Target> target;
    std::optional<PortGame::GameScreen> shown;
    FrameCap cap = GameThread::Uncapped{};
    std::optional<uint64_t> appliedIntervalNs;
    // How the engine's start went; tried on the first refresh with a window.
    std::optional<std::expected<void, PortGame::StartError>> started;
    unsigned refreshes = 0;
#if GTA2_ALLOC_CHECK
    std::optional<uint64_t> played; // refreshes in play in a row
#endif
    while (true)
    {
        Inbox inbox;
        {
            std::unique_lock<std::mutex> lock(gMu);
            gWake.wait(lock,
                       [&] { return gInbox.stop || gInbox.eventCount > 0 || gInbox.tasks || target.has_value(); });
            inbox = gInbox;
            gInbox.eventCount = 0;
            gInbox.tasks = false;
            gInbox.capChange.reset();
        }
        if (inbox.capChange)
        {
            cap = *inbox.capChange;
        }
        for (size_t i = 0; i < inbox.eventCount; ++i)
        {
            std::visit(Overloaded{
                           [&](const SetWindowEvent& event) {
                               if (target)
                               {
                                   Detach(*egl, *target);
                               }
                               target = Attach(*egl, event.window);
                           },
                           [](const ResizeEvent& event) { PortGame::OnResize(event.width, event.height); },
                           [&](const ClearWindowEvent& event) {
                               if (target)
                               {
                                   Detach(*egl, *target);
                                   target.reset();
                               }
                               {
                                   const std::lock_guard<std::mutex> lock(gMu);
                                   gInbox.clearedTicket = event.ticket;
                               }
                               gCleared.notify_all();
                           },
                       },
                       inbox.events[i]);
        }
        if (inbox.stop)
        {
            break;
        }
        if (inbox.tasks)
        {
            RunTasks(env);
        }
        if (!target)
        {
            continue;
        }
        if (!started)
        {
            started = PortGame::StartEngine(gGameDir);
            CallStatic(env, gOnEngineStarted, static_cast<jint>(PortGame::StartId(*started)));
        }
        // Checked every refresh: the display's rates are known only some time after start, and may change.
        const RefreshPeriods periods = QueryRefreshPeriods();
        const uint64_t intervalNs = SwapIntervalNs(cap, ShortestRefreshNs(periods));
        if (appliedIntervalNs != intervalNs)
        {
            appliedIntervalNs = intervalNs;
            SwappyGL_setSwapIntervalNS(intervalNs);
        }
#if GTA2_ALLOC_CHECK
        const AllocCheck::Counts allocsBefore = AllocCheck::ThisThread();
        // Past the warm-up, every allocation site in a refresh of play is logged once, game code included.
        AllocCheck::Watch(played.value_or(0) >= kAllocWarmupRefreshes);
#endif
        const double startMs = gta2_port_now_ms();
        if (++refreshes % kPaceLogEvery == 0)
        {
            LogPace(startMs, periods);
        }
        const PortGame::GameScreen screen = PortGame::Refresh(env);
        if (shown != screen)
        {
            shown = screen;
            CallStatic(env, gOnScreenShown, static_cast<jint>(screen));
        }
#if GTA2_ALLOC_CHECK
        // Swappy's swap allocates a sync-fence node per frame and frees it on its own thread; only the game's own
        // refresh is checked.
        AllocCheck::Watch(false);
        played = NextPlayRefreshes(played, screen);
        CheckRefreshAllocations(played, AllocCheck::Since(allocsBefore, AllocCheck::ThisThread()));
#endif
        Swap(*egl, *target);
    }

    if (target)
    {
        Detach(*egl, *target);
    }
    PortGame::Shutdown();
    EndEgl(*egl);
    Jni::Vm()->DetachCurrentThread();
}
} // namespace

namespace GameThread
{
void Start(JNIEnv* env, jobject activity, const std::string& gameDir)
{
    if (gThread)
    {
        return;
    }
    gGameNative = Jni::GlobalClass(env, kGameNative);
    GTA2_ASSERT(gGameNative != nullptr, "GameNative class missing");
    gRunTasks = env->GetStaticMethodID(gGameNative, "runTasks", "()V");
    gOnEngineStarted = env->GetStaticMethodID(gGameNative, "onEngineStarted", "(I)V");
    gOnScreenShown = env->GetStaticMethodID(gGameNative, "onScreenShown", "(I)V");
    GTA2_ASSERT(gRunTasks && gOnEngineStarted && gOnScreenShown, "GameNative callbacks missing");
    if (SwappyGL_init(env, activity))
    {
        SwappyGL_injectTracer(&kTracer);
    }
    else
    {
        LOGE("Swappy unavailable: frames go straight to the compositor");
    }
    gGameDir = gameDir;
    gThread.emplace(Run);
}

void SetWindow(ANativeWindow* window)
{
    GTA2_ASSERT(window != nullptr, "no window");
    Post(SetWindowEvent{window});
}

void Resize(int width, int height)
{
    Post(ResizeEvent{.width = width, .height = height});
}

void ClearWindow()
{
    unsigned ticket = 0;
    {
        const std::lock_guard<std::mutex> lock(gMu);
        ticket = ++gInbox.nextTicket;
    }
    Post(ClearWindowEvent{ticket});
    std::unique_lock<std::mutex> lock(gMu);
    gCleared.wait(lock, [&] { return gInbox.clearedTicket >= ticket; });
}

void WakeForTasks()
{
    {
        const std::lock_guard<std::mutex> lock(gMu);
        gInbox.tasks = true;
    }
    gWake.notify_one();
}

void SetFrameCap(FrameCap cap)
{
    {
        const std::lock_guard<std::mutex> lock(gMu);
        gInbox.capChange = cap;
    }
    gWake.notify_one();
}

void Stop()
{
    if (!gThread)
    {
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(gMu);
        gInbox.stop = true;
    }
    gWake.notify_one();
    gThread->join();
    gThread.reset();
    SwappyGL_destroy();
}
} // namespace GameThread

auto gta2_port_frame_time_ms() -> uint32_t
{
    return FrameTimeMs(gta2_port_now_ms(), PresentMs());
}
