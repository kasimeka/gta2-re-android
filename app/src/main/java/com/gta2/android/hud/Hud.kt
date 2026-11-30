package com.gta2.android.hud

import com.gta2.android.common.NativeLibrary

/** The HUD slice's facade: in-game HUD scale and edge anchoring. Game thread. */
internal object Hud {
    fun setHudScale(scale: Float) = HudNative.setHudScale(scale)

    fun setHudEdges(on: Boolean) = HudNative.setHudEdges(on)
}

/** Bound by port/hud/hud_jni.cpp. */
private object HudNative {
    init {
        NativeLibrary.load()
    }

    external fun setHudScale(scale: Float)
    external fun setHudEdges(on: Boolean)
}
