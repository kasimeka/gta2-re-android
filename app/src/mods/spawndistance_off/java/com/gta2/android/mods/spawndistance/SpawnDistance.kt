// A stub keeps the slice's contract and ignores what it is given.
@file:Suppress("UnusedParameter")

package com.gta2.android.mods.spawndistance

/**
 * Built instead of the spawn-distance slice when it is compiled out (`-Pgta2.spawnDistance=false`): cars and peds spawn
 * at the original distance.
 */
internal object SpawnDistance {
    fun setMultiple(multiple: Float) = Unit
}
