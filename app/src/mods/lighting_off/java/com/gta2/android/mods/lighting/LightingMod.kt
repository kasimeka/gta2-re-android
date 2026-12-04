package com.gta2.android.mods.lighting

import com.gta2.android.port.settings.ModSlice

/**
 * Built instead of the lighting slice when it is compiled out (`-Pgta2.fancyLighting=false`): no settings, rows or
 * effect.
 */
internal object LightingMod : ModSlice<Unit> by ModSlice.Absent
