package com.gta2.android.rendering

import com.gta2.android.common.NativeLibrary

/** Camera, interpolation and view width; bound by port/rendering/rendering_jni.cpp. */
internal object RenderingNative {
    init {
        NativeLibrary.load()
    }

    external fun setViewWidth(width: Int): Int
    external fun setCamera(mode: Int, heightBias: Float)
    external fun setInterpolation(on: Boolean)

    /** Keeps the camera at its zoomed-out height instead of rising and falling with driving speed. */
    external fun setBirdsEyeCamera(on: Boolean)
}
