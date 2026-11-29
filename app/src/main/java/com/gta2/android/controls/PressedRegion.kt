package com.gta2.android.controls

import com.gta2.android.dualscreen.Box
import kotlin.math.ceil
import kotlin.math.floor

/** Buttons the renderer can show pressed at once at most: kMaxControlButtons in port/rendering/controls_layer.h. */
internal const val MAX_CONTROL_BUTTONS = 16

/**
 * Where the pressed look goes: each button's box (grown by its outline, kept on the surface) and the whole-pixel
 * rectangle holding them all, the only part of the pressed look the renderer keeps.
 */
internal data class PressedRegion(val left: Int, val top: Int, val width: Int, val height: Int, val boxes: List<Box>) {
    init {
        require(width > 0 && height > 0) { "an empty pressed region" }
        require(boxes.size in 1..MAX_CONTROL_BUTTONS) { "${boxes.size} buttons, the renderer takes 1..$MAX_CONTROL_BUTTONS" }
    }

    /** Boxes as the renderer takes them: left, top, right, bottom per button. */
    fun boxArray(): FloatArray = FloatArray(boxes.size * 4) { i ->
        val b = boxes[i / 4]
        when (i % 4) {
            0 -> b.left
            1 -> b.top
            2 -> b.right
            else -> b.bottom
        }
    }

    companion object {
        /** The region for [buttons] on a [surfaceW] x [surfaceH] surface; null when none of them is on it. */
        fun of(buttons: List<Box>, outline: Float, surfaceW: Int, surfaceH: Int): PressedRegion? {
            val w = surfaceW.toFloat()
            val h = surfaceH.toFloat()
            val boxes = buttons.map { b ->
                Box(
                    (b.left - outline).coerceIn(0f, w),
                    (b.top - outline).coerceIn(0f, h),
                    (b.right + outline).coerceIn(0f, w),
                    (b.bottom + outline).coerceIn(0f, h)
                )
            }
            val all = boxes.reduceOrNull(Box::union) ?: return null
            val left = floor(all.left).toInt()
            val top = floor(all.top).toInt()
            val width = ceil(all.right).toInt() - left
            val height = ceil(all.bottom).toInt() - top
            return if (width > 0 && height > 0) PressedRegion(left, top, width, height, boxes) else null
        }
    }
}
