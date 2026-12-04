package com.gta2.android.mods.radar

import com.gta2.android.port.settings.ModSlice

/** Built instead of the radar slice when it is compiled out (`-Pgta2.radar=false`): no settings, rows or effect. */
internal object RadarMod : ModSlice<Unit> by ModSlice.Absent
