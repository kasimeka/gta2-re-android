package com.gta2.android.lighting

import com.gta2.android.common.NativeLibrary

/** Dynamic lighting and day/night toggles; bound by port/lighting/lighting_jni.cpp (no-ops when compiled out). */
internal object LightingNative {
    init {
        NativeLibrary.load()
    }

    external fun setFancyLighting(on: Boolean)
    external fun setDayNightCycle(on: Boolean)
}
