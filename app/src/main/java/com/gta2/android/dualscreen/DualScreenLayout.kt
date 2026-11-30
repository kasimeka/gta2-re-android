package com.gta2.android.dualscreen

import kotlin.math.max
import kotlin.math.min

/** A rectangle in view pixels, filled in place: the layout runs while playing and must not allocate. */
class Box {
    var left = 0f
        private set
    var top = 0f
        private set
    var right = 0f
        private set
    var bottom = 0f
        private set

    fun set(left: Float, top: Float, right: Float, bottom: Float): Box {
        this.left = left
        this.top = top
        this.right = right
        this.bottom = bottom
        return this
    }

    fun set(other: Box): Box = set(other.left, other.top, other.right, other.bottom)

    /** Grows to hold the rectangle ([left], [top], [right], [bottom]) as well. */
    fun include(left: Float, top: Float, right: Float, bottom: Float): Box =
        set(min(this.left, left), min(this.top, top), max(this.right, right), max(this.bottom, bottom))
}

enum class PanelStyle { STICK, BUTTONS, STRIP }

/** Background panels for portrait dual-screen, filled in place by [DualScreenLayout]; the HUD boxes also go to the native renderer. */
class DualScreenPanels {
    val hudLeft = Box()
    val hudRight = Box()

    /** The stick's sheet left of the buttons' (classic), or the utility strip above them (compact). */
    val firstSheet = Box()
    var firstSheetStyle = PanelStyle.STICK
        internal set
    val buttonsSheet = Box()
}

/**
 * Lowest drawn HUD pixel on one side of the quadrant split, in view pixels, or none while nothing is drawn there.
 * An optional without the boxing a `Float?` costs: NaN, never a measured row, stands for none, and only [fold] reads it.
 */
@JvmInline
value class HudBottom @PublishedApi internal constructor(@PublishedApi internal val px: Float) {
    inline fun <R> fold(none: () -> R, some: (Float) -> R): R = if (px.isNaN()) none() else some(px)

    /** The lower of the two sides' bottoms; none only when neither has one. */
    fun lowest(other: HudBottom): HudBottom = when {
        px.isNaN() -> other
        other.px.isNaN() -> this
        else -> HudBottom(max(px, other.px))
    }

    companion object {
        val NONE = HudBottom(Float.NaN)

        /** The native renderer sends a negative row for none. */
        fun fromNative(px: Float): HudBottom = if (px < 0f) NONE else HudBottom(px)
    }
}

/** Both sides' [HudBottom]s in one Long, so the pair crosses threads in one write. */
@JvmInline
value class HudContent(val bits: Long) {
    constructor(left: HudBottom, right: HudBottom) :
        this((left.px.toRawBits().toLong() shl 32) or (right.px.toRawBits().toLong() and 0xFFFF_FFFFL))

    val left: HudBottom get() = HudBottom(Float.fromBits((bits ushr 32).toInt()))
    val right: HudBottom get() = HudBottom(Float.fromBits(bits.toInt()))

    companion object {
        val UNKNOWN = HudContent(HudBottom.NONE, HudBottom.NONE)
    }
}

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
    fun classic(w: Float, h: Float, pad: Float, stick: Box, buttons: Box, hud: HudContent, out: DualScreenPanels) {
        val top = h * VIEWPORT_FRAC
        val split = ((stick.right + buttons.left) / 2f).coerceIn(w * MIN_SPLIT, w * MAX_SPLIT)
        val leftBottom = hudBottomOverControls(top, h, pad, hud.left, stick)
        val rightBottom = hudBottomOverControls(top, h, pad, hud.right, buttons)
        out.hudLeft.set(0f, top, split, leftBottom)
        out.hudRight.set(split, top, w, rightBottom)
        out.firstSheet.set(0f, leftBottom, split, h)
        out.firstSheetStyle = PanelStyle.STICK
        out.buttonsSheet.set(split, rightBottom, w, h)
    }

    /** HUD quadrants, then the utility strip, then the thumb panel, stacked down to the screen bottom. */
    fun compact(w: Float, h: Float, pad: Float, stripContent: Float, thumbs: Box, hud: HudContent, out: DualScreenPanels) {
        val top = h * VIEWPORT_FRAC
        val span = h - top
        val hudSheet = hudHeight(hud.left.lowest(hud.right), top, h) + pad
        val stripSheet = stripContent + 2f * pad
        val thumbsSheet = h - (thumbs.top - pad)
        val hudBottom = top + firstShare(span, hudSheet, stripSheet + thumbsSheet, h)
        val thumbsTop = hudBottom + laterShare(span, stripSheet, hudSheet + stripSheet + thumbsSheet)
        val split = w * HUD_SPLIT
        out.hudLeft.set(0f, top, split, hudBottom)
        out.hudRight.set(split, top, w, hudBottom)
        out.firstSheet.set(0f, hudBottom, w, thumbsTop)
        out.firstSheetStyle = PanelStyle.STRIP
        out.buttonsSheet.set(0f, thumbsTop, w, h)
    }

    private fun hudBottomOverControls(top: Float, h: Float, pad: Float, hudContentBottom: HudBottom, controls: Box): Float =
        top + firstShare(h - top, hudHeight(hudContentBottom, top, h) + pad, h - (controls.top - pad), h)

    private fun hudHeight(contentBottom: HudBottom, top: Float, h: Float): Float =
        contentBottom.fold({ h * UNKNOWN_HUD_FRAC }) { max(it - top, h * MIN_HUD_FRAC) }

    /**
     * Height of the first (HUD) sheet atop sheets holding [rest] in a column of height [span]. Spare space is shared
     * in proportion to each sheet's content; if the content doesn't fit, the HUD sheet gives way.
     */
    private fun firstShare(span: Float, first: Float, rest: Float, h: Float): Float {
        val total = first + rest
        return if (total <= span) first * span / total else max(span - rest, h * MIN_HUD_FRAC)
    }

    /** Height of a sheet below the HUD's holding [content], in a column of height [span] whose sheets hold [total]. */
    private fun laterShare(span: Float, content: Float, total: Float): Float =
        if (total <= span) content * span / total else content
}
