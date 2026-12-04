package com.gta2.android.port.controls

import kotlin.math.hypot
import kotlin.math.min

/** What the touch stick is: none (menus), an analog disc, a disc pressing direction keys, or a steering slider. */
internal enum class StickKind {
    NONE,
    ANALOG,
    KEYS,
    SLIDER,
}

internal fun stickKind(pad: Pad, walk: WalkStick, scheme: ControlScheme): StickKind =
    when (pad) {
        Pad.MENU -> StickKind.NONE
        Pad.ON_FOOT ->
            when (walk) {
                WalkStick.EIGHT_WAY -> StickKind.ANALOG
                WalkStick.STEER_SLIDER -> StickKind.SLIDER
            }
        Pad.IN_CAR ->
            when (scheme) {
                ControlScheme.COMPACT -> StickKind.KEYS
                ControlScheme.CLASSIC -> StickKind.SLIDER
            }
    }

/** Whether the game gets the knob as an analog stick (its offset from the centre), or no analog stick at all. */
internal enum class Analog {
    OFF,
    KNOB,
}

/** What the stick asks of the game: direction keys and the analog stick, in one Int so a move allocates nothing. */
@JvmInline
internal value class StickDrive private constructor(private val bits: Int) {
    constructor(
        direction: Direction,
        analog: Analog,
    ) : this(
        direction.steer.ordinal or
            (direction.throttle.ordinal shl THROTTLE_BITS_AT) or
            (analog.ordinal shl ANALOG_BITS_AT)
    )

    val direction: Direction
        get() =
            Direction(Steer.entries[bits and AXIS_MASK], Throttle.entries[(bits ushr THROTTLE_BITS_AT) and AXIS_MASK])

    val analog: Analog
        get() = Analog.entries[bits ushr ANALOG_BITS_AT]

    companion object {
        val RELEASED = StickDrive(Direction.NONE, Analog.OFF)
    }
}

/** Where the knob sits for a touch at [touch]: clamped inside the disc, or slid along the slider. */
internal fun stickKnob(kind: StickKind, stick: StickGeometry, touch: Point): Point {
    val c = stick.centre
    return when (kind) {
        StickKind.NONE -> c
        StickKind.ANALOG,
        StickKind.KEYS -> {
            val dx = touch.x - c.x
            val dy = touch.y - c.y
            val dist = hypot(dx, dy)
            if (dist > CENTRED_PX) {
                val reach = min(dist, stick.radius)
                Point(c.x + dx / dist * reach, c.y + dy / dist * reach)
            } else {
                c
            }
        }
        StickKind.SLIDER -> Point(c.x + slid(stick, touch), c.y)
    }
}

/** What a touch at [touch] asks of the game. */
internal fun stickDrive(kind: StickKind, stick: StickGeometry, touch: Point): StickDrive =
    when (kind) {
        StickKind.NONE -> StickDrive.RELEASED
        StickKind.ANALOG -> if (centred(stick, touch)) StickDrive.RELEASED else StickDrive(Direction.NONE, Analog.KNOB)
        StickKind.KEYS ->
            if (centred(stick, touch)) {
                StickDrive.RELEASED
            } else {
                val n = stick.normalised(stickKnob(kind, stick, touch))
                val steer =
                    when {
                        n.x < -DISC_STEER_DEADZONE -> Steer.LEFT
                        n.x > DISC_STEER_DEADZONE -> Steer.RIGHT
                        else -> Steer.NONE
                    }
                val throttle =
                    when {
                        n.y < -DISC_GAS_DEADZONE -> Throttle.UP
                        n.y > DISC_BRAKE_DEADZONE -> Throttle.DOWN
                        else -> Throttle.NONE
                    }
                StickDrive(Direction(steer, throttle), Analog.OFF)
            }
        StickKind.SLIDER -> {
            val dx = slid(stick, touch)
            val dead = slideReach(stick) * SLIDER_DEADZONE
            val steer =
                when {
                    dx < -dead -> Steer.LEFT
                    dx > dead -> Steer.RIGHT
                    else -> Steer.NONE
                }
            StickDrive(Direction(steer, Throttle.NONE), Analog.OFF)
        }
    }

/** The knob's radius on the disc and on the slider. */
internal fun discKnobRadius(stick: StickGeometry): Float = stick.radius * KNOB_ON_DISC

internal fun sliderKnobRadius(stick: StickGeometry): Float = stick.halfH * KNOB_ON_SLIDER

private fun centred(stick: StickGeometry, touch: Point): Boolean =
    hypot(touch.x - stick.centre.x, touch.y - stick.centre.y) <= CENTRED_PX

// The slider's knob stays inside the track's rounded ends.
private fun slideReach(stick: StickGeometry): Float = stick.halfW - stick.halfH * KNOB_ON_SLIDER

private fun slid(stick: StickGeometry, touch: Point): Float {
    val reach = slideReach(stick)
    return (touch.x - stick.centre.x).coerceIn(-reach, reach)
}

/** How the controls react to the game switching pads. */
internal enum class ModeChange {
    KEEP,

    /** Into or out of the menus: let go of everything. */
    RELEASE_ALL,

    /** Between on foot and in a car: a held stick means what the new pad makes of it. */
    REAIM_STICK,
}

internal fun onModeChange(prev: Pad, next: Pad): ModeChange =
    if (prev == next) {
        ModeChange.KEEP
    } else {
        when (prev) {
            Pad.MENU -> ModeChange.RELEASE_ALL
            Pad.ON_FOOT,
            Pad.IN_CAR ->
                when (next) {
                    Pad.MENU -> ModeChange.RELEASE_ALL
                    Pad.ON_FOOT,
                    Pad.IN_CAR -> ModeChange.REAIM_STICK
                }
        }
    }

// A touch this close to the disc's centre (pixels) has no direction.
private const val CENTRED_PX = 1e-3f

// Fractions of the disc's radius.
private const val DISC_STEER_DEADZONE = 0.22f
private const val DISC_GAS_DEADZONE = 0.22f
private const val DISC_BRAKE_DEADZONE = 0.28f
private const val KNOB_ON_DISC = 0.40f

// Fractions of the slider's reach, and of its track's half-height.
private const val SLIDER_DEADZONE = 0.20f
private const val KNOB_ON_SLIDER = 0.72f

private const val THROTTLE_BITS_AT = 2
private const val ANALOG_BITS_AT = 4
private const val AXIS_MASK = (1 shl THROTTLE_BITS_AT) - 1
