package com.gta2.android.controls

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.view.View
import android.widget.FrameLayout

/**
 * The stick's knob, a view of its own over the touch overlay: following a thumb only moves it (a translation, no
 * redraw), so neither the overlay's drawing nor its cached layer is touched while the stick is held.
 */
// Only ever created in code, never inflated from XML.
@android.annotation.SuppressLint("ViewConstructor")
internal class StickKnob(context: Context) : View(context) {
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
    private var radius = 0f

    init {
        isClickable = false
        isFocusable = false
    }

    /** Centred on (cx, cy) in the overlay's coordinates; a new radius or colour redraws, a move does not. */
    fun place(cx: Float, cy: Float, r: Float, color: Int) {
        if (r != radius) {
            radius = r
            val size = (2f * r).toInt().coerceAtLeast(1)
            layoutParams = FrameLayout.LayoutParams(size, size)
        }
        if (paint.color != color) {
            paint.color = color
            invalidate()
        }
        translationX = cx - r
        translationY = cy - r
    }

    override fun onDraw(canvas: Canvas) {
        canvas.drawCircle(radius, radius, radius, paint)
    }
}
