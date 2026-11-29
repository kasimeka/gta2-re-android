package com.gta2.android.dualscreen

import com.gta2.android.common.NativeLibrary

/** Dual-screen toggle and panel geometry; bound by port/dualscreen (no-ops when compiled out). */
internal object DualScreenNative {
    init {
        NativeLibrary.load()
    }

    external fun setEnabled(on: Boolean)
    external fun setPanels(
        leftL: Float, leftT: Float, leftR: Float, leftB: Float,
        rightL: Float, rightT: Float, rightR: Float, rightB: Float
    )
    external fun setViewportHudScale(scale: Float)

    /** Status bar and display cutout height at the top of the screen, in pixels; zone names sit just below it. */
    external fun setTopInset(px: Float)

    /** Lowest HUD pixel left and right of the quadrant split, in view pixels; -1 when nothing is drawn there. */
    @Volatile
    var hudContentListener: ((left: Float, right: Float) -> Unit)? = null

    @JvmStatic
    fun onHudContentChanged(left: Float, right: Float) {
        hudContentListener?.invoke(left, right)
    }
}
