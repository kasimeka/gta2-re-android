package com.gta2.android.rendering

import com.gta2.android.common.NativeLibrary

/** Camera, interpolation and view width; bound by port/rendering/rendering_jni.cpp. */
internal object RenderingNative {
    init {
        NativeLibrary.load()
    }

    external fun setViewWidth(width: Int): Int
    /** How much further out than the original the camera sees: 1 = as the original, 2 = twice as far. */
    external fun setCameraZoom(zoom: Float)
    external fun setInterpolation(on: Boolean)

    /** Keeps the camera at its zoomed-out height instead of rising and falling with driving speed. */
    external fun setBirdsEyeCamera(on: Boolean)
}
