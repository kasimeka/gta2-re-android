package com.gta2.android.port.hud

import com.gta2.android.common.NativeLibrary

/** The HUD slice's facade: in-game HUD scale. Game thread. */
internal object Hud {
    fun setHudScale(scale: Float) = HudNative.setHudScale(scale)
}

/** Bound by src/android/port/hud/hud_jni.cpp. */
private object HudNative {
    init {
        NativeLibrary.load()
    }

    external fun setHudScale(scale: Float)
}
