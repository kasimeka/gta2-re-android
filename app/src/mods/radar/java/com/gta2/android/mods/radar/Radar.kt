package com.gta2.android.mods.radar

import com.gta2.android.common.NativeLibrary

/** The radar slice's facade. Game thread, which draws the radar with the HUD. */
internal object Radar {
    fun setRadar(mode: RadarMode) = RadarNative.setRadar(mode.id)

    /** The radar's size as a multiple of its usual one (0.5 to 2). */
    fun setSize(multiple: Float) = RadarNative.setRadarSize(multiple)
}

/** Bound by port/android/mods/radar. */
private object RadarNative {
    init {
        NativeLibrary.load()
    }

    external fun setRadar(id: Int)

    external fun setRadarSize(multiple: Float)
}
