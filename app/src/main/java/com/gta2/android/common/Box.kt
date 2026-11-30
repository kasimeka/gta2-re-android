package com.gta2.android.common

import kotlin.math.max
import kotlin.math.min

/** A rectangle in view pixels, filled in place: layouts run while playing and must not allocate. */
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
