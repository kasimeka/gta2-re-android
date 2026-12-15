package com.gta2.android.port.controls

import com.gta2.android.common.Orientation
import com.gta2.android.common.highFloat
import com.gta2.android.common.lowFloat
import com.gta2.android.common.packFloats
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.min
import kotlin.math.sqrt

/** What the touch stick does on foot: an 8-way analog stick, or a steering slider with GO and REV. */
internal enum class WalkStick {
    EIGHT_WAY,
    STEER_SLIDER,
}

/** Whether portrait shows the dual-screen panels around the HUD and the controls. */
internal enum class PortraitPanels {
    OFF,
    DUAL_SCREEN,
}

/** The controls' look in one orientation; opacity and scale are kept to what the overlay draws sensibly. */
internal class OrientedControls(opacity: Float, scale: Float, val scheme: ControlScheme) {
    val opacity: Float = opacity.coerceIn(MIN_OPACITY, MAX_OPACITY)
    val scale: Float = scale.coerceIn(MIN_SCALE, MAX_SCALE)
}

/** How the player set the touch controls up. */
internal class OverlayConfig(
    val walk: WalkStick,
    private val portrait: OrientedControls,
    private val landscape: OrientedControls,
    val portraitPanels: PortraitPanels,
    val showMultiplayerButton: Boolean = false,
    val inMultiplayerGame: Boolean = false,
) {
    fun of(orientation: Orientation): OrientedControls =
        when (orientation) {
            Orientation.PORTRAIT -> portrait
            Orientation.LANDSCAPE -> landscape
        }

    companion object {
        val DEFAULT =
            OrientedControls(0.30f, 0.75f, ControlScheme.CLASSIC).let {
                OverlayConfig(WalkStick.EIGHT_WAY, it, it, PortraitPanels.OFF)
            }
    }
}

/** A point in view pixels, both coordinates in one Long so touch code passes it around without allocating. */
@JvmInline
internal value class Point private constructor(private val bits: Long) {
    constructor(x: Float, y: Float) : this(packFloats(x, y))

    val x: Float
        get() = highFloat(bits)

    val y: Float
        get() = lowFloat(bits)
}

internal sealed interface Shape {
    /** Half the width and height of the box holding the shape. */
    val extentX: Float
    val extentY: Float

    class Circle(val r: Float) : Shape {
        override val extentX: Float
            get() = r

        override val extentY: Float
            get() = r
    }

    class Rect(val halfW: Float, val halfH: Float) : Shape {
        override val extentX: Float
            get() = halfW

        override val extentY: Float
            get() = halfH
    }
}

/** Whether a touch ([dx], [dy]) from a button's centre presses it; a little slop beyond the drawn edge helps thumbs. */
internal fun hit(shape: Shape, dx: Float, dy: Float): Boolean =
    when (shape) {
        is Shape.Circle -> hypot(dx, dy) <= shape.r * ROUND_SLOP
        is Shape.Rect -> abs(dx) <= shape.halfW * RECT_SLOP_X && abs(dy) <= shape.halfH * RECT_SLOP_Y
    }

/** Which buttons move together: the compact strip's centre on their dual-screen panel. */
internal enum class Row {
    FIXED,
    STRIP,
}

internal class Placement(val cx: Float, val cy: Float, val shape: Shape, val row: Row = Row.FIXED) {
    /** The centre's y once the strip has moved by [stripShift]. */
    fun centreY(stripShift: Float): Float =
        when (row) {
            Row.FIXED -> cy
            Row.STRIP -> cy + stripShift
        }
}

/**
 * The stick as a disc ([centre], [radius]), and as a steering slider: a track of half-size [halfW] x [halfH] centred on
 * [track], its knob sliding sideways around [centre].
 */
internal class StickGeometry(
    val centre: Point,
    val radius: Float,
    val halfW: Float,
    val halfH: Float,
    val track: Point,
) {
    /** [knob]'s offset from the centre, each axis -1..1 of the radius. */
    fun normalised(knob: Point): Point = Point((knob.x - centre.x) / radius, (knob.y - centre.y) / radius)
}

/** Where a touch takes the stick: left of [maxX] and below [minY]. */
internal class Zone(private val maxX: Float, private val minY: Float) {
    fun contains(x: Float, y: Float): Boolean = x < maxX && y > minY
}

/** Where everything sits for one size, scale and scheme; built off the touch path, never changed. */
internal class ControlsLayout(
    /** The size everything is measured in, a tenth of the short side times the scale. */
    val unit: Float,
    val scheme: ControlScheme,
    val stick: StickGeometry,
    val stickZone: Zone,
    // Indexed by ButtonId.ordinal.
    private val placements: Array<Placement>,
) {
    init {
        check(placements.size == ButtonId.entries.size) {
            "${placements.size} placements for ${ButtonId.entries.size} buttons"
        }
    }

    operator fun get(id: ButtonId): Placement = placements[id.ordinal]
}

internal fun layoutControls(w: Int, h: Int, scale: Float, scheme: ControlScheme): ControlsLayout {
    val m = Metrics(w.toFloat(), h.toFloat(), scale, Orientation.of(w, h))
    return when (scheme) {
        ControlScheme.CLASSIC ->
            ControlsLayout(
                m.unit,
                scheme,
                classicStick(m),
                stickZone(scheme, m),
                Array(ButtonId.entries.size) { classicPlacement(ButtonId.entries[it], m) },
            )
        ControlScheme.COMPACT -> {
            val stick = compactStick(m)
            val thumbsTop =
                minOf(
                    stick.centre.y - stick.radius,
                    top(compactFire(m)),
                    top(compactCar(m)),
                    top(compactJump(m)),
                )
            val stripY = thumbsTop - m.unit * PANEL_PAD_UNITS * 2f - m.rSmall * STRIP_SIZE
            ControlsLayout(
                m.unit,
                scheme,
                stick,
                stickZone(scheme, m),
                Array(ButtonId.entries.size) { compactPlacement(ButtonId.entries[it], m, stripY) },
            )
        }
    }
}

/** The measures every placement builds on. */
private class Metrics(val w: Float, val h: Float, scale: Float, val orientation: Orientation) {
    val unit = (min(w, h) / 10f) * scale
    val rBig = unit * 0.96f
    val rMed = unit * 0.82f
    val rSmall = unit * 0.64f

    // Smaller than ESC and OPT in both schemes: a classic small button (rSmall * 0.88), a compact strip slot's half
    // height.
    val rRadio = rSmall * 0.7f

    // The right thumb's corner, and the jump button above it.
    val rx = w - unit * 2.05f
    val by = h - unit * 2.05f
    val jumpX = rx + unit * 0.15f
    val jumpY = by - unit * 2.15f

    // Landscape's row of small buttons at the bottom centre.
    val bottomY = h - unit * 1.15f
}

private fun stickZone(scheme: ControlScheme, m: Metrics): Zone =
    when (scheme) {
        ControlScheme.CLASSIC -> Zone(m.w * CLASSIC_STICK_ZONE_X, m.h * CLASSIC_STICK_ZONE_Y)
        ControlScheme.COMPACT -> Zone(m.w * COMPACT_STICK_ZONE_X, m.h * COMPACT_STICK_ZONE_Y)
    }

private fun circle(cx: Float, cy: Float, r: Float) = Placement(cx, cy, Shape.Circle(r))

private fun top(p: Placement): Float = p.cy - p.shape.extentY

// The stick sits up and inward from the bottom-left corner.
// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun classicStick(m: Metrics): StickGeometry {
    val centre = Point(m.unit * 3.15f, m.h - m.unit * 2.85f)
    return StickGeometry(centre, m.unit * 1.85f, m.unit * 2.15f, m.unit * 1.05f, centre)
}

// A 2D thumb stick in the bottom panel, anchored to the bottom-left corner in control units so a smaller scale keeps
// it in the corner. The steering slider keeps the classic track, and slides around this centre.
// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun compactStick(m: Metrics): StickGeometry {
    val classic = classicStick(m)
    val centre = Point(m.unit * 3.0f, m.h - m.unit * 2.55f)
    return StickGeometry(centre, m.unit * 1.95f, classic.halfW, classic.halfH, classic.track)
}

// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun classicPlacement(id: ButtonId, m: Metrics): Placement {
    val u = m.unit
    val dCx = u * 3.1f
    val dCy = m.h - u * 2.85f
    val dStep = u * 1.35f
    val small = m.rSmall * 0.88f
    return when (id) {
        ButtonId.MENU_UP -> circle(dCx, dCy - dStep, m.rMed * 0.92f)
        ButtonId.MENU_DOWN -> circle(dCx, dCy + dStep, m.rMed * 0.92f)
        ButtonId.MENU_LEFT -> circle(dCx - dStep, dCy, m.rMed * 0.92f)
        ButtonId.MENU_RIGHT -> circle(dCx + dStep, dCy, m.rMed * 0.92f)
        ButtonId.MENU_OK -> circle(m.rx, m.by - u * 0.4f, m.rBig)
        ButtonId.MENU_BACK -> circle(m.rx - u * 2.1f, m.by + u * 0.1f, m.rMed)
        ButtonId.MENU_OPTIONS ->
            when (m.orientation) {
                Orientation.PORTRAIT -> circle(m.jumpX, m.jumpY - u * 1.95f, small)
                Orientation.LANDSCAPE -> circle(m.w * 0.5f + u * 0.8f, m.bottomY, small)
            }
        ButtonId.MENU_MULTIPLAYER ->
            when (m.orientation) {
                Orientation.PORTRAIT -> circle(m.jumpX - u * 1.45f, m.jumpY - u * 1.95f, small)
                Orientation.LANDSCAPE -> circle(m.w * 0.5f - u * 0.8f, m.bottomY, small)
            }
        ButtonId.GO -> circle(m.rx, m.by, m.rBig)
        ButtonId.REVERSE -> circle(m.rx - u * 2.15f, m.by + u * 0.2f, m.rMed)
        ButtonId.FIRE -> circle(m.rx - u * 1.55f, m.by - u * 1.75f, m.rMed)
        ButtonId.JUMP -> circle(m.jumpX, m.jumpY, m.rMed * 0.92f)
        ButtonId.CAR -> circle(m.rx - u * 3.45f, m.by - u * 1.35f, m.rMed * 0.92f)
        ButtonId.HORN -> circle(m.rx - u * 4.05f, m.by + u * 0.25f, m.rSmall)
        ButtonId.WEAPON_PREV -> circle(m.rx - u * 3.1f, m.by - u * 3.05f, m.rSmall)
        ButtonId.WEAPON_NEXT -> circle(m.rx - u * 1.55f, m.by - u * 3.35f, m.rSmall)
        // Portrait nests the small buttons like a honeycomb, each in the notch between two below it with the same gap
        // (ESC between W- and W+, PAUSE between W+ and OPT), so the dual-screen controls panel stays short; landscape
        // puts them side by side at the bottom centre, clear of city names and corner HUDs.
        ButtonId.ESCAPE ->
            when (m.orientation) {
                Orientation.PORTRAIT -> circle(m.jumpX - u * 2.68f, m.jumpY - u * 2.09f, small)
                Orientation.LANDSCAPE -> circle(m.w * 0.5f - u * 1.6f, m.bottomY, small)
            }
        ButtonId.PAUSE ->
            when (m.orientation) {
                Orientation.PORTRAIT -> circle(m.jumpX - u * 1.16f, m.jumpY - u * 2.4f, small)
                Orientation.LANDSCAPE -> circle(m.w * 0.5f, m.bottomY, small)
            }
        ButtonId.OPTIONS ->
            when (m.orientation) {
                Orientation.PORTRAIT -> circle(m.jumpX, m.jumpY - u * 1.95f, small)
                Orientation.LANDSCAPE -> circle(m.w * 0.5f + u * 1.6f, m.bottomY, small)
            }
        ButtonId.MULTIPLAYER ->
            when (m.orientation) {
                Orientation.PORTRAIT -> circle(m.jumpX - u * 1.16f, m.jumpY - u * 2.4f, small)
                Orientation.LANDSCAPE -> circle(m.w * 0.5f, m.bottomY, small)
            }
        // The radio pair, smaller still, beside the stick in every layout.
        ButtonId.RADIO_NEXT -> radioBesideStick(classicStick(m), m, Side.RIGHT)
        ButtonId.RADIO_PREV -> radioBesideStick(classicStick(m), m, Side.LEFT)
    }
}

// The radio pair above the stick's top corners, previous on the left: clear of the disc and the strip above it, and
// no wider than the steering slider, so it never widens the stick's panel.
// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun radioBesideStick(s: StickGeometry, m: Metrics, side: Side): Placement {
    // Off the stick's ring by a clear gap, not touching it: diagonally, or steeper when the slider is narrower.
    val reach = s.radius + m.rRadio + m.unit * 0.35f
    val dx = min(reach / sqrt(2f), s.halfW - m.rRadio)
    val dy = sqrt(reach * reach - dx * dx)
    return circle(s.centre.x + side.sign * dx, s.centre.y - dy, m.rRadio)
}

/** Which way from a centre: [sign] scales a horizontal offset. */
private enum class Side(val sign: Float) {
    LEFT(-1f),
    RIGHT(1f),
}

// A tight arc of three big action buttons inside the bottom panel, anchored to the bottom-right corner in control
// units.
// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun compactFire(m: Metrics) = circle(m.w - m.unit * 2.3f, m.h - m.unit * 1.78f, m.rBig * 1.05f)

// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun compactCar(m: Metrics) = circle(m.w - m.unit * 3.7f, m.h - m.unit * 3.55f, m.rMed * 0.96f)

// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun compactJump(m: Metrics) = circle(m.w - m.unit * 1.5f, m.h - m.unit * 3.66f, m.rMed * 0.96f)

// A layout table: each number places or sizes the control it names, in control units or screen fractions.
@Suppress("MagicNumber")
private fun compactPlacement(id: ButtonId, m: Metrics, stripY: Float): Placement =
    when (id) {
        ButtonId.FIRE -> compactFire(m)
        ButtonId.CAR -> compactCar(m)
        ButtonId.JUMP -> compactJump(m)
        // The utility strip sits directly on top of the thumb controls' panel, left to right.
        ButtonId.ESCAPE -> stripSlot(0, m, stripY)
        ButtonId.PAUSE -> stripSlot(1, m, stripY)
        ButtonId.OPTIONS -> stripSlot(2, m, stripY)
        ButtonId.HORN -> stripSlot(3, m, stripY)
        ButtonId.WEAPON_PREV -> stripSlot(4, m, stripY)
        ButtonId.WEAPON_NEXT -> stripSlot(5, m, stripY)
        ButtonId.RADIO_NEXT -> radioBesideStick(compactStick(m), m, Side.RIGHT)
        ButtonId.RADIO_PREV -> radioBesideStick(compactStick(m), m, Side.LEFT)
        ButtonId.MENU_UP,
        ButtonId.MENU_DOWN,
        ButtonId.MENU_LEFT,
        ButtonId.MENU_RIGHT,
        ButtonId.MENU_OK,
        ButtonId.MENU_BACK,
        ButtonId.MENU_OPTIONS,
        ButtonId.MENU_MULTIPLAYER,
        ButtonId.GO,
        ButtonId.REVERSE -> classicPlacement(id, m)
        ButtonId.MULTIPLAYER -> stripSlot(1, m, stripY)
    }

// Rectangles fit their labels better than circles in this narrow row; sized from the control unit like everything
// else, so they follow the touch-controls scale.
private fun stripSlot(slot: Int, m: Metrics, stripY: Float): Placement {
    val halfH = m.rSmall * STRIP_SIZE
    return Placement(m.w * (slot + HALF) / STRIP_SLOTS, stripY, Shape.Rect(halfH * STRIP_SLOT_ASPECT, halfH), Row.STRIP)
}

/** The padding around controls inside their dual-screen panels, in units. */
internal const val PANEL_PAD_UNITS = 0.55f

private const val MIN_OPACITY = 0.15f
private const val HALF = 0.5f
// A strip slot's width over its height.
private const val STRIP_SLOT_ASPECT = 1.5f
private const val MAX_OPACITY = 1.0f
private const val MIN_SCALE = 0.40f
private const val MAX_SCALE = 1.30f

private const val ROUND_SLOP = 1.25f
private const val RECT_SLOP_X = 1.15f
private const val RECT_SLOP_Y = 1.25f

private const val CLASSIC_STICK_ZONE_X = 0.45f
private const val CLASSIC_STICK_ZONE_Y = 0.25f
private const val COMPACT_STICK_ZONE_X = 0.56f
private const val COMPACT_STICK_ZONE_Y = 0.72f

private const val STRIP_SLOTS = 6
private const val STRIP_SIZE = 0.78f
