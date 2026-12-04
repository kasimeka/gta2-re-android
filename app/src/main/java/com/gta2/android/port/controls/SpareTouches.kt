package com.gta2.android.port.controls

/**
 * Who takes the touches while it [wanted]s them (the radar's pause map): only the pause screen's buttons still take
 * theirs, and the stick stands aside. Moves and lifts come for every pointer; it follows only those it was handed.
 * Every call on the UI thread; positions in view pixels.
 */
internal interface SpareTouches {
    val wanted: Boolean

    fun down(pointer: Int, at: Point)

    fun move(pointer: Int, at: Point)

    fun up(pointer: Int)

    /** The gesture was taken away (the system cancelled it): forget every pointer. */
    fun cancel()
}
