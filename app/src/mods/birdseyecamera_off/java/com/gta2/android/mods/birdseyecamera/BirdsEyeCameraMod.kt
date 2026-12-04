package com.gta2.android.mods.birdseyecamera

import com.gta2.android.port.settings.ModSlice

/**
 * Built instead of the bird's-eye camera slice when it is compiled out (`-Pgta2.birdsEyeCamera=false`): no settings,
 * rows or effect.
 */
internal object BirdsEyeCameraMod : ModSlice<Unit> by ModSlice.Absent
