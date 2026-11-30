package com.gta2.android.dualscreen

/** Built instead of the dual-screen slice when it is compiled out (`-Pgta2.dualScreen=false`): every call does nothing. */
internal object DualScreenNative {
    fun setEnabled(on: Boolean) = Unit

    fun setPanels(
        leftL: Float, leftT: Float, leftR: Float, leftB: Float,
        rightL: Float, rightT: Float, rightR: Float, rightB: Float
    ) = Unit

    fun setViewportHudScale(scale: Float) = Unit

    fun setTopInset(px: Float) = Unit

    fun interface HudContentListener {
        fun onHudContentChanged(content: HudContent)
    }

    /** Never called: nothing measures the HUD. */
    var hudContentListener: HudContentListener? = null
}
