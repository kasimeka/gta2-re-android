package com.gta2.android.dualscreen

import kotlin.math.max
import kotlin.math.min

/** A rectangle in view pixels. */
data class Box(val left: Float, val top: Float, val right: Float, val bottom: Float) {
    fun union(other: Box) = Box(min(left, other.left), min(top, other.top), max(right, other.right), max(bottom, other.bottom))

    companion object {
        fun circle(cx: Float, cy: Float, r: Float) = Box(cx - r, cy - r, cx + r, cy + r)
    }
}

enum class PanelStyle { STICK, BUTTONS, STRIP }

data class ControlPanel(val box: Box, val style: PanelStyle)

/** Background panels for portrait dual-screen; the HUD boxes are also sent to the native renderer. */
data class DualScreenPanels(val hudLeft: Box, val hudRight: Box, val controls: List<ControlPanel>)

/** Lowest drawn HUD pixel left and right of the quadrant split, in view pixels; negative = unknown. */
data class HudContent(val leftBottom: Float, val rightBottom: Float)

/**
 * Panels tile the band under the world view with no gaps; neighbouring bevels touch. Each column is
 * shared in proportion to what its sheets hold, so spare space spreads evenly instead of pooling in one sheet.
 */
object DualScreenLayout {
    const val VIEWPORT_FRAC = 0.50f
    private const val HUD_SPLIT = 0.42f
    private const val MIN_SPLIT = 0.30f
    private const val MAX_SPLIT = 0.60f
    private const val MIN_HUD_FRAC = 0.08f
    private const val UNKNOWN_HUD_FRAC = 0.12f

    /** Two columns: HUD quadrant over the stick panel on the left, over the buttons panel on the right. */
    fun classic(w: Float, h: Float, pad: Float, stick: Box, buttons: Box, hud: HudContent): DualScreenPanels {
        val top = h * VIEWPORT_FRAC
        val split = ((stick.right + buttons.left) / 2f).coerceIn(w * MIN_SPLIT, w * MAX_SPLIT)
        val leftBottom = hudBottomOverControls(top, h, pad, hud.leftBottom, stick)
        val rightBottom = hudBottomOverControls(top, h, pad, hud.rightBottom, buttons)
        return DualScreenPanels(
            hudLeft = Box(0f, top, split, leftBottom),
            hudRight = Box(split, top, w, rightBottom),
            controls = listOf(
                ControlPanel(Box(0f, leftBottom, split, h), PanelStyle.STICK),
                ControlPanel(Box(split, rightBottom, w, h), PanelStyle.BUTTONS)
            )
        )
    }

    /** HUD quadrants, then the utility strip, then the thumb panel, stacked down to the screen bottom. */
    fun compact(w: Float, h: Float, pad: Float, stripContent: Float, thumbs: Box, hud: HudContent): DualScreenPanels {
        val top = h * VIEWPORT_FRAC
        val hudContent = hudHeight(max(hud.leftBottom, hud.rightBottom), top, h) + pad
        val (hudH, stripH) = shareColumn(h - top, listOf(hudContent, stripContent + 2f * pad, h - (thumbs.top - pad)), h)
        val hudBottom = top + hudH
        val thumbsTop = hudBottom + stripH
        val split = w * HUD_SPLIT
        return DualScreenPanels(
            hudLeft = Box(0f, top, split, hudBottom),
            hudRight = Box(split, top, w, hudBottom),
            controls = listOf(
                ControlPanel(Box(0f, hudBottom, w, thumbsTop), PanelStyle.STRIP),
                ControlPanel(Box(0f, thumbsTop, w, h), PanelStyle.BUTTONS)
            )
        )
    }

    private fun hudBottomOverControls(top: Float, h: Float, pad: Float, hudContentBottom: Float, controls: Box): Float {
        val (hudH, _) = shareColumn(h - top, listOf(hudHeight(hudContentBottom, top, h) + pad, h - (controls.top - pad)), h)
        return top + hudH
    }

    private fun hudHeight(contentBottom: Float, top: Float, h: Float): Float =
        if (contentBottom < 0f) h * UNKNOWN_HUD_FRAC else max(contentBottom - top, h * MIN_HUD_FRAC)

    /**
     * Heights for sheets stacked top to bottom in a column of height [span]. Spare space is shared in
     * proportion to each sheet's content; if the content doesn't fit, the first (HUD) sheet gives way.
     */
    private fun shareColumn(span: Float, contents: List<Float>, h: Float): List<Float> {
        val total = contents.sum()
        if (total <= span) return contents.map { it * span / total }
        val rest = contents.drop(1).sum()
        return listOf(max(span - rest, h * MIN_HUD_FRAC)) + contents.drop(1)
    }
}
