package com.gta2.android.rendering

import com.gta2.android.common.NativeLibrary

/** The rendering slice's facade: the game's view width and camera zoom. Game thread. */
internal object Rendering {
    fun setViewWidth(width: Int) {
        RenderingNative.setViewWidth(width)
    }

    /** How much further out than the original the camera sees: 1 = as the original, 2 = twice as far. */
    fun setCameraZoom(zoom: Float) = RenderingNative.setCameraZoom(zoom)
}

/** Bound by port/rendering/rendering_jni.cpp. */
private object RenderingNative {
    init {
        NativeLibrary.load()
    }

    external fun setViewWidth(width: Int): Int
    external fun setCameraZoom(zoom: Float)
}
