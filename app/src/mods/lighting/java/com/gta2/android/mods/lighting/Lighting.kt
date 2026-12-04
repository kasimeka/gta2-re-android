package com.gta2.android.mods.lighting

import com.gta2.android.common.NativeLibrary

/** The lighting slice's facade: whether the dynamic lights are on. Game thread, which reads it while drawing. */
internal object Lighting {
    fun setFancyLighting(on: Boolean) = LightingNative.setFancyLighting(on)
}

/** Bound by src/android/mods/lighting/lighting_jni.cpp. */
private object LightingNative {
    init {
        NativeLibrary.load()
    }

    external fun setFancyLighting(on: Boolean)
}
