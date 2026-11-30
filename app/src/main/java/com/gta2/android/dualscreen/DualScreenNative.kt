package com.gta2.android.dualscreen

import com.gta2.android.common.NativeLibrary

/**
 * Dual-screen toggle and panel geometry; bound by port/dualscreen (no-ops when compiled out). Call the setters on
 * the game's thread, which reads what they set while drawing.
 */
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

    fun interface HudContentListener {
        fun onHudContentChanged(content: HudContent)
    }

    /** Called on the game's thread when the HUD's extent changed by a pixel or more. */
    @Volatile
    var hudContentListener: HudContentListener? = null

    /** Lowest HUD pixel left and right of the quadrant split, in view pixels; negative when nothing is drawn there. */
    @JvmStatic
    fun onHudContentChanged(left: Float, right: Float) {
        hudContentListener?.onHudContentChanged(HudContent(HudBottom.fromNative(left), HudBottom.fromNative(right)))
    }
}
