package com.gta2.android.dualscreen

import com.gta2.android.common.Box
import com.gta2.android.common.highFloat
import com.gta2.android.common.lowFloat
import com.gta2.android.common.packFloats
import kotlin.math.max

enum class PanelStyle {
    STICK,
    BUTTONS,
    STRIP,
}

/**
 * Background panels for portrait dual-screen, filled in place by [DualScreen]'s layouts; the HUD
 * boxes also go to the native renderer.
 */
class DualScreenPanels {
    val hudLeft = Box()
    val hudRight = Box()

    /**
     * The stick's sheet left of the buttons' (classic), or the utility strip above them (compact).
     */
    val firstSheet = Box()
    var firstSheetStyle = PanelStyle.STICK
        internal set

    val buttonsSheet = Box()
}

/**
 * How far below the panels' top the lowest drawn HUD pixel on one side of the quadrant split is, in
 * view pixels, or none while nothing is drawn there. An optional without the boxing a `Float?`
 * costs: NaN, never a measured row, stands for none, and only [fold] reads it.
 */
@JvmInline
value class HudBottom @PublishedApi internal constructor(@PublishedApi internal val px: Float) {
    inline fun <R> fold(none: () -> R, some: (Float) -> R): R = if (px.isNaN()) none() else some(px)

    /** The lower of the two sides' bottoms; none only when neither has one. */
    fun lowest(other: HudBottom): HudBottom =
        when {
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
    constructor(
        left: HudBottom,
        right: HudBottom,
    ) : this(packFloats(left.px, right.px))

    val left: HudBottom
        get() = HudBottom(highFloat(bits))

    val right: HudBottom
        get() = HudBottom(lowFloat(bits))

    companion object {
        val UNKNOWN = HudContent(HudBottom.NONE, HudBottom.NONE)
    }
}

/** Takes the HUD content the renderer measured, on the game's thread. */
fun interface HudContentListener {
    fun onHudContentChanged(content: HudContent)
}
