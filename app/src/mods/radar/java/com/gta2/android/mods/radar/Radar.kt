package com.gta2.android.mods.radar

import com.gta2.android.common.NativeLibrary

/** The radar slice's facade. Game thread, which draws the radar with the HUD. */
internal object Radar {
    fun setRadar(mode: RadarMode) = RadarNative.setRadar(mode.id)
}

/** Bound by port/android/mods/radar. */
private object RadarNative {
    init {
        NativeLibrary.load()
    }

    external fun setRadar(id: Int)
}
