package com.gta2.android.game

import android.app.Activity
import android.view.Surface
import com.gta2.android.common.NativeLibrary

/** Engine lifecycle and the game's thread; bound by port/game/game_jni.cpp. */
internal object GameNative {
    init {
        NativeLibrary.load()
    }

    /** Starts the game's thread (frame pacing for [activity]); the engine starts in [gameDir] once it has a window. */
    external fun start(gameDir: String, activity: Activity)

    /** The window to draw into, its size, and its end (returns once the game's thread has let go of it). */
    external fun surfaceCreated(surface: Surface)
    external fun surfaceChanged(width: Int, height: Int)
    external fun surfaceDestroyed()

    /** Calls are waiting in [GameThread]. Any thread. */
    external fun wakeForTasks()

    /** How often frames may be drawn. Any thread. */
    external fun setFrameCapUncapped()
    external fun setFrameCapFps(fps: Int)

    /** On the game's thread (post it). */
    external fun setPaused(paused: Boolean)

    /** Ends the game's thread and waits for it. */
    external fun shutdown()

    /** Called on the game's thread once the engine tried to start: 0 when it runs. */
    @Volatile
    var engineStartedListener: ((Int) -> Unit)? = null

    /** Called on the game's thread when a refresh shows a different [GameScreen]. */
    @Volatile
    var screenListener: ((GameScreen) -> Unit)? = null

    @JvmStatic
    fun runTasks() = GameThread.runPending()

    @JvmStatic
    fun onEngineStarted(code: Int) {
        engineStartedListener?.invoke(code)
    }

    @JvmStatic
    fun onScreenShown(id: Int) {
        screenListener?.invoke(GameScreen.fromId(id))
    }
}
