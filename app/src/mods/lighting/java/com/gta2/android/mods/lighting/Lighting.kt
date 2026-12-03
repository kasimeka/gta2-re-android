package com.gta2.android.mods.lighting

import com.gta2.android.common.NativeLibrary

/**
 * The lighting slice's facade: dynamic lighting and the day/night cycle. Game thread, which reads them while drawing.
 */
internal object Lighting {
    fun setFancyLighting(on: Boolean) = LightingNative.setFancyLighting(on)

    fun setDayNightCycle(on: Boolean) = LightingNative.setDayNightCycle(on)
}

/** Bound by port/android/mods/lighting/lighting_jni.cpp. */
private object LightingNative {
    init {
        NativeLibrary.load()
    }

    external fun setFancyLighting(on: Boolean)

    external fun setDayNightCycle(on: Boolean)
}
