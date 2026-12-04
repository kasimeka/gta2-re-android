package com.gta2.android.port.rendering

/** How often frames may be drawn. */
sealed interface FrameCap {
    /** On every display refresh. */
    data object Uncapped : FrameCap

    /** At most [fps] frames a second. */
    data class Fps(val fps: Int) : FrameCap {
        init {
            require(fps > 0) { "a frame cap needs a positive rate, got $fps" }
        }
    }

    /** The stricter of the two caps; returns one of the two instances, so it never allocates. */
    fun tighter(other: FrameCap): FrameCap =
        when (this) {
            Uncapped -> other
            is Fps ->
                when (other) {
                    Uncapped -> this
                    is Fps -> if (other.fps < fps) other else this
                }
        }
}
