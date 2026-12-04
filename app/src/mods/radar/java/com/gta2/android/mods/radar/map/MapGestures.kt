package com.gta2.android.mods.radar.map

import com.gta2.android.port.controls.Point
import com.gta2.android.port.controls.SpareTouches
import kotlin.math.hypot

/** What the fingers do to the pause map: drags in view pixels, pinches about a point, a double tap's way back. */
internal interface MapMoves {
    fun pan(dx: Float, dy: Float)

    fun zoom(factor: Float, focusX: Float, focusY: Float)

    fun recentre()
}

/**
 * The fingers on the map: none, one (a tap until it wanders, then a drag) or two (a pinch). Further ones are ignored.
 */
private sealed interface Hold {
    data object Free : Hold

    class One(val id: Int, val start: Point, val startMs: Long) : Hold {
        var at = start
        var dragged = false
    }

    class Two(val first: Int, var firstAt: Point, val second: Int, var secondAt: Point) : Hold
}

/** A tap that ended, which a second one close by soon after makes a double tap. */
private class Tap(val at: Point, val ms: Long)

/**
 * The pause map's fingers, while [shown]: one drags the map, two pinch it about their middle (and drag it by it); two
 * quick taps in one place go back to the player. UI thread.
 */
internal class MapGestures(
    private val moves: MapMoves,
    private val shown: () -> Boolean,
    private val clockMs: () -> Long,
    private val tapSlopPx: Float,
) : SpareTouches {
    private var hold: Hold = Hold.Free
    private var lastTap: Tap? = null

    override val wanted: Boolean
        get() = shown()

    override fun down(pointer: Int, at: Point) {
        hold =
            when (val h = hold) {
                Hold.Free -> Hold.One(pointer, at, clockMs())
                is Hold.One -> Hold.Two(h.id, h.at, pointer, at)
                is Hold.Two -> h
            }
    }

    override fun move(pointer: Int, at: Point) {
        when (val h = hold) {
            Hold.Free -> Unit
            is Hold.One ->
                if (pointer == h.id) {
                    moves.pan(at.x - h.at.x, at.y - h.at.y)
                    h.at = at
                    if (distance(at, h.start) > tapSlopPx) h.dragged = true
                }
            is Hold.Two -> pinch(h, pointer, at)
        }
    }

    override fun up(pointer: Int) {
        hold =
            when (val h = hold) {
                Hold.Free -> h
                is Hold.One -> if (pointer == h.id) Hold.Free.also { tapped(h) } else h
                is Hold.Two ->
                    when (pointer) {
                        h.first -> afterPinch(h.second, h.secondAt)
                        h.second -> afterPinch(h.first, h.firstAt)
                        else -> h
                    }
            }
    }

    override fun cancel() {
        hold = Hold.Free
    }

    // The finger that moved drags the middle half as far; the span's change zooms about the middle.
    private fun pinch(h: Hold.Two, pointer: Int, at: Point) {
        val moving = if (pointer == h.first) h.firstAt else if (pointer == h.second) h.secondAt else return
        val still = if (pointer == h.first) h.secondAt else h.firstAt
        val before = distance(moving, still)
        val after = distance(at, still)
        moves.pan((at.x - moving.x) / 2f, (at.y - moving.y) / 2f)
        if (before > 0f) moves.zoom(after / before, (at.x + still.x) / 2f, (at.y + still.y) / 2f)
        if (pointer == h.first) h.firstAt = at else h.secondAt = at
    }

    // One finger left after a pinch drags on; it was never a tap.
    private fun afterPinch(id: Int, at: Point): Hold = Hold.One(id, at, clockMs()).also { it.dragged = true }

    private fun tapped(h: Hold.One) {
        val now = clockMs()
        if (h.dragged || now - h.startMs > TAP_MS) return
        val previous = lastTap
        lastTap =
            if (previous != null && now - previous.ms <= DOUBLE_TAP_MS && distance(h.start, previous.at) <= tapSlopPx) {
                moves.recentre()
                null
            } else {
                Tap(h.start, now)
            }
    }

    private companion object {
        // A tap is a finger down and up again this quickly; a double tap, two within this of each other.
        const val TAP_MS = 250L
        const val DOUBLE_TAP_MS = 350L

        fun distance(a: Point, b: Point): Float = hypot(a.x - b.x, a.y - b.y)
    }
}
