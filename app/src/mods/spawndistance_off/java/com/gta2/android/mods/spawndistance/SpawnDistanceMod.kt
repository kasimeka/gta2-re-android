package com.gta2.android.mods.spawndistance

import com.gta2.android.port.settings.ModSlice

/**
 * Built instead of the spawn-distance slice when it is compiled out (`-Pgta2.spawnDistance=false`): no settings, rows
 * or effect.
 */
internal object SpawnDistanceMod : ModSlice<Unit> by ModSlice.Absent
