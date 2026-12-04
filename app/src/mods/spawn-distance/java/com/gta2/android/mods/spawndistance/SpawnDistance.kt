package com.gta2.android.mods.spawndistance

import com.gta2.android.common.NativeLibrary

/** The spawn-distance slice's facade. Game thread, which reads the multiple while updating the camera. */
internal object SpawnDistance {
    /** How far off screen cars and peds spawn and despawn, as a multiple of the original distance (1 to 2). */
    fun setMultiple(multiple: Float) = SpawnDistanceNative.setSpawnDistance(multiple)
}

/** Bound by src/android/mods/spawn-distance. */
private object SpawnDistanceNative {
    init {
        NativeLibrary.load()
    }

    external fun setSpawnDistance(multiple: Float)
}
