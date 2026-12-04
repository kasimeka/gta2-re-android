package com.gta2.android.port.controls

internal enum class Steer(val key: GameKey?) {
    NONE(null),
    LEFT(GameKey.LEFT),
    RIGHT(GameKey.RIGHT),
}

internal enum class Throttle(val key: GameKey?) {
    NONE(null),
    UP(GameKey.UP),
    DOWN(GameKey.DOWN),
}

/** The direction keys held, both axes in one Int so input code passes it around without allocating. */
@JvmInline
internal value class Direction private constructor(private val bits: Int) {
    constructor(steer: Steer, throttle: Throttle) : this(steer.ordinal or (throttle.ordinal shl THROTTLE_SHIFT))

    val steer: Steer
        get() = Steer.entries[bits and STEER_MASK]

    val throttle: Throttle
        get() = Throttle.entries[bits ushr THROTTLE_SHIFT]

    companion object {
        val NONE = Direction(Steer.NONE, Throttle.NONE)
    }
}

private const val THROTTLE_SHIFT = 2
private const val STEER_MASK = (1 shl THROTTLE_SHIFT) - 1
