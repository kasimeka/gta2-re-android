package com.gta2.android.port.game

import android.app.Activity
import android.view.Surface
import com.gta2.android.common.NativeLibrary

/** Engine lifecycle and the game's thread; bound by src/android/port/game/game_jni.cpp. */
@Suppress("TooManyFunctions") // one function per native entry point
internal object GameNative {
    init {
        NativeLibrary.load()
    }

    /**
     * Starts the game's thread (frame pacing for [activity]); the engine starts in [gameDir] once it has a window, with
     * its saves in [mediaDir]/player.
     */
    external fun start(gameDir: String, mediaDir: String, activity: Activity)

    /** The window to draw into, its size, and its end (returns once the game's thread has let go of it). */
    external fun surfaceCreated(surface: Surface)

    external fun surfaceChanged(width: Int, height: Int)

    external fun surfaceDestroyed()

    /** Calls are waiting in [GameThread]. Any thread. */
    external fun wakeForTasks()

    /** How often frames may be drawn. Any thread. */
    external fun setFrameCapUncapped()

    external fun setFrameCapFps(fps: Int)

    /** A dialog opened over the game. On the game's thread (post it). */
    external fun pauseForOverlay()

    /** The app left the foreground; an active game also enters its pause screen. On the game's thread (post it). */
    external fun pauseForBackground()

    /** The app came back. On the game's thread (post it). */
    external fun resume()

    /** Ends the game's thread and waits for it. */
    external fun shutdown()

    /** Called on the game's thread once the engine tried to start. */
    @Volatile var engineStartedListener: ((EngineStart) -> Unit)? = null

    /** Called on the game's thread when a refresh shows a different [GameScreen]. */
    @Volatile var screenListener: ((GameScreen) -> Unit)? = null

    @JvmStatic fun runTasks() = GameThread.runPending()

    @JvmStatic
    fun onEngineStarted(id: Int) {
        engineStartedListener?.invoke(EngineStart.fromId(id))
    }

    @JvmStatic
    fun onScreenShown(id: Int) {
        screenListener?.invoke(GameScreen.fromId(id))
    }
}
