// A stub keeps the slice's contract and ignores what it is given.
@file:Suppress("UnusedParameter")

package com.gta2.android.features.dualscreen

import android.view.View
import com.gta2.android.common.Box

/**
 * Built instead of the dual-screen slice when it is compiled out (`-Pgta2.dualScreen=false`): the setters do nothing,
 * and nothing lays out panels, since GameConfig picks PortraitPanels.DUAL_SCREEN only when Feature.DUAL_SCREEN is
 * built.
 */
internal object DualScreen {
    /** Never called: nothing measures the HUD. */
    var hudContentListener: HudContentListener? = null

    fun setEnabled(on: Boolean) = Unit

    fun setViewportHudScale(scale: Float) = Unit

    fun setHudPanels(left: Box, right: Box) = Unit

    // Fills the caller's preallocated panels in place, so a layout allocates nothing; its inputs stay flat.
    @Suppress("LongParameterList")
    fun layOutClassic(
        w: Float,
        h: Float,
        pad: Float,
        stick: Box,
        buttons: Box,
        hud: HudContent,
        out: DualScreenPanels,
    ): Unit = error("dual-screen is compiled out")

    // Fills the caller's preallocated panels in place, so a layout allocates nothing; its inputs stay flat.
    @Suppress("LongParameterList")
    fun layOutCompact(
        w: Float,
        h: Float,
        pad: Float,
        stripContent: Float,
        thumbs: Box,
        hud: HudContent,
        out: DualScreenPanels,
    ): Unit = error("dual-screen is compiled out")

    fun trackTopInset(root: View, onGameThread: (Runnable) -> Unit) = Unit
}
