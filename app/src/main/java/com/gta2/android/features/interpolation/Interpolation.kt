package com.gta2.android.features.interpolation

import com.gta2.android.common.NativeLibrary

/** The interpolation slice's facade: whether frames between logic steps are interpolated. Game thread. */
internal object Interpolation {
    fun setEnabled(on: Boolean) = InterpolationNative.setInterpolation(on)
}

/** Bound by src/android/features/interpolation/interpolation_jni.cpp. */
private object InterpolationNative {
    init {
        NativeLibrary.load()
    }

    external fun setInterpolation(on: Boolean)
}
