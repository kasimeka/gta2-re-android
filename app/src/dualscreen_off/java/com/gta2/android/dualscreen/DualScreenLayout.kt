package com.gta2.android.dualscreen

/**
 * Built instead of the dual-screen slice when it is compiled out. The overlay lays out panels only for
 * PortraitPanels.DUAL_SCREEN, which GameConfig picks only when Feature.DUAL_SCREEN is built.
 */
object DualScreenLayout {
    fun classic(w: Float, h: Float, pad: Float, stick: Box, buttons: Box, hud: HudContent, out: DualScreenPanels): Unit =
        error("dual-screen is compiled out")

    fun compact(w: Float, h: Float, pad: Float, stripContent: Float, thumbs: Box, hud: HudContent, out: DualScreenPanels): Unit =
        error("dual-screen is compiled out")
}
