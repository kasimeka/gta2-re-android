package com.gta2.android.controls

import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min

/** Buttons the renderer can show pressed at once at most: kMaxControlButtons in port/controls/controls_layer.h. */
internal const val MAX_CONTROL_BUTTONS = 16

/**
 * Where the pressed look goes: each button's box (grown by its outline, kept on the surface) and the whole-pixel
 * rectangle holding them all, the only part of the pressed look the renderer keeps. Filled in place by [fill].
 */
internal class PressedRegion {
    var left = 0
        private set

    var top = 0
        private set

    var width = 0
        private set

    var height = 0
        private set

    var count = 0
        private set

    /** Boxes as the renderer takes them: left, top, right, bottom per button, [count] buttons. */
    val boxes = FloatArray(MAX_CONTROL_BUTTONS * 4)

    /**
     * The region for [count] buttons whose boxes are in [buttons] (left, top, right, bottom each), on a [surfaceW] x
     * [surfaceH] surface; false, and nothing to read, when none of them is on it.
     */
    fun fill(buttons: FloatArray, count: Int, outline: Float, surfaceW: Int, surfaceH: Int): Boolean {
        require(count in 0..MAX_CONTROL_BUTTONS) { "$count buttons, the renderer takes up to $MAX_CONTROL_BUTTONS" }
        if (count == 0) return false
        val w = surfaceW.toFloat()
        val h = surfaceH.toFloat()
        var minLeft = w
        var minTop = h
        var maxRight = 0f
        var maxBottom = 0f
        for (i in 0 until count) {
            val at = i * 4
            val l = (buttons[at] - outline).coerceIn(0f, w)
            val t = (buttons[at + 1] - outline).coerceIn(0f, h)
            val r = (buttons[at + 2] + outline).coerceIn(0f, w)
            val b = (buttons[at + 3] + outline).coerceIn(0f, h)
            boxes[at] = l
            boxes[at + 1] = t
            boxes[at + 2] = r
            boxes[at + 3] = b
            minLeft = min(minLeft, l)
            minTop = min(minTop, t)
            maxRight = max(maxRight, r)
            maxBottom = max(maxBottom, b)
        }
        left = floor(minLeft).toInt()
        top = floor(minTop).toInt()
        width = ceil(maxRight).toInt() - left
        height = ceil(maxBottom).toInt() - top
        this.count = count
        return width > 0 && height > 0
    }
}
