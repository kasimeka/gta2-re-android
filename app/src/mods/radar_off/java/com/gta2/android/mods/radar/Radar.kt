// A stub keeps the slice's contract and ignores what it is given.
@file:Suppress("UnusedParameter")

package com.gta2.android.mods.radar

/** Built instead of the radar slice when it is compiled out (`-Pgta2.radar=false`): no radar. */
internal object Radar {
    fun setRadar(mode: RadarMode) = Unit

    fun setSize(multiple: Float) = Unit

    fun setHudArrows(arrows: HudArrows) = Unit
}
