package com.gta2.android.common

import com.gta2.android.BuildConfig
import java.util.EnumSet

/** An optional feature that a build flag can compile out. */
internal enum class Feature {
    FANCY_LIGHTING,
    DUAL_SCREEN,
    BIRDS_EYE_CAMERA,
    CHURCH_ARROW,
    RADAR,
    SPAWN_DISTANCE,
    SOUND_3D;

    companion object {
        /** The features this build has. */
        val BUILT: Set<Feature> =
            entries.filterTo(EnumSet.noneOf(Feature::class.java)) {
                when (it) {
                    FANCY_LIGHTING -> BuildConfig.FANCY_LIGHTING
                    DUAL_SCREEN -> BuildConfig.DUAL_SCREEN
                    BIRDS_EYE_CAMERA -> BuildConfig.BIRDS_EYE_CAMERA
                    CHURCH_ARROW -> BuildConfig.CHURCH_ARROW
                    RADAR -> BuildConfig.RADAR
                    SPAWN_DISTANCE -> BuildConfig.SPAWN_DISTANCE
                    SOUND_3D -> BuildConfig.SOUND_3D
                }
            }
    }
}
