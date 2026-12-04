package com.gta2.android.mods.churcharrow

import com.gta2.android.port.settings.ModSlice

/**
 * Built instead of the church arrow slice when it is compiled out (`-Pgta2.churchArrow=false`): no settings, rows or
 * effect.
 */
internal object ChurchArrowMod : ModSlice<Unit> by ModSlice.Absent
