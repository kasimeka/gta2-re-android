package com.gta2.android.game

import com.gta2.android.common.NativeLibrary

/** Engine lifecycle; bound by port/game/game_jni.cpp. */
internal object GameNative {
    init {
        NativeLibrary.load()
    }

    external fun start(gameDir: String): Int
    external fun surfaceCreated()
    external fun surfaceChanged(width: Int, height: Int)
    external fun drawFrame(): Int
    external fun setPaused(paused: Boolean)
    external fun shutdown()
}
