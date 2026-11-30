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
