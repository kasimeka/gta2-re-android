package com.gta2.android.common

internal enum class Orientation {
    PORTRAIT,
    LANDSCAPE;

    companion object {
        fun of(w: Int, h: Int): Orientation = if (h > w) PORTRAIT else LANDSCAPE
    }
}

/** A laid-out surface's size in pixels; only built once both sides are known. */
internal class SurfaceSize private constructor(val width: Int, val height: Int) {
    val orientation: Orientation
        get() = Orientation.of(width, height)

    companion object {
        /** Null while the surface is not laid out yet (a side of 0). */
        fun of(width: Int, height: Int): SurfaceSize? =
            if (width > 0 && height > 0) SurfaceSize(width, height) else null
    }
}
