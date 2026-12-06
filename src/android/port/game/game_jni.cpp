// Natives of com.gta2.android.port.game: the app's lifecycle calls, each handed over to the game's thread.
#include "android/common/jni_registry.h"
#include "android/port/game/game_thread.h"
#include "android/natives.h"

#include <android/native_window_jni.h>
#include <jni.h>

#include <array>
#include <optional>
#include <string>

#include "common/gta2_assert.h"
#include "common/normalise_path.h"
#include "game/game.h"

namespace
{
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
void PauseForOverlayNative(JNIEnv* /*unused*/, jobject /*unused*/)
{
    PortGame::Pause(PortGame::PauseReason::Overlay);
}

void PauseForBackgroundNative(JNIEnv* /*unused*/, jobject /*unused*/)
{
    PortGame::Pause(PortGame::PauseReason::Background);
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
        Jni::Native("pauseForOverlay", "()V", PauseForOverlayNative),
        Jni::Native("pauseForBackground", "()V", PauseForBackgroundNative),
        Jni::Native("resume", "()V", ResumeNative),
        Jni::Native("shutdown", "()V", ShutdownNative),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/port/game/GameNative", kMethods);
}
} // namespace PortGame
