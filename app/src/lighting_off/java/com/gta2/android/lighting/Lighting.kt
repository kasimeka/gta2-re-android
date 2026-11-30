package com.gta2.android.lighting

/**
 * Built instead of the lighting slice when it is compiled out (`-Pgta2.fancyLighting=false`): the original lighting
 * stays.
 */
internal object Lighting {
    fun setFancyLighting(on: Boolean) = Unit

    fun setDayNightCycle(on: Boolean) = Unit
}
