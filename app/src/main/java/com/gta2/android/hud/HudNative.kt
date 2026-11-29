package com.gta2.android.hud

import com.gta2.android.common.NativeLibrary

/** In-game HUD scale and edge anchoring; bound by port/hud/hud_jni.cpp. */
internal object HudNative {
    init {
        NativeLibrary.load()
    }

    external fun setHudScale(scale: Float)
    external fun setHudEdges(on: Boolean)
}
