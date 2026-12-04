package com.gta2.android.mods

import com.gta2.android.mods.birdseyecamera.BirdsEyeCameraMod
import com.gta2.android.mods.churcharrow.ChurchArrowMod
import com.gta2.android.mods.lighting.LightingMod
import com.gta2.android.mods.radar.RadarMod
import com.gta2.android.mods.spawndistance.SpawnDistanceMod
import com.gta2.android.port.settings.ModSlice

/** The registration list: every mod, in the order of their rows on the Mods tab (one compiled out is Absent). */
internal object Mods {
    val ALL: List<ModSlice<*>> = listOf(LightingMod, RadarMod, ChurchArrowMod, BirdsEyeCameraMod, SpawnDistanceMod)
}
