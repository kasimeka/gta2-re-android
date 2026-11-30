package com.gta2.android.lighting

import com.gta2.android.common.NativeLibrary

/**
 * Dynamic lighting and day/night toggles; bound by port/lighting/lighting_jni.cpp (no-ops when compiled out). Call
 * them on the game's thread, which reads what they set while drawing.
 */
internal object LightingNative {
    init {
        NativeLibrary.load()
    }

    external fun setFancyLighting(on: Boolean)
    external fun setDayNightCycle(on: Boolean)
}
