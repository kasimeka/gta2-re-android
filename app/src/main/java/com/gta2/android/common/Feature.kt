package com.gta2.android.common

import com.gta2.android.BuildConfig
import java.util.EnumSet

/** An optional slice (app/build.gradle.kts) whose absence the rest of the app works around. */
internal enum class Feature {
    FANCY_LIGHTING,
    DUAL_SCREEN,
    SOUND_3D;

    companion object {
        /** The features this build has. */
        val BUILT: Set<Feature> =
            entries.filterTo(EnumSet.noneOf(Feature::class.java)) {
                when (it) {
                    FANCY_LIGHTING -> BuildConfig.FANCY_LIGHTING
                    DUAL_SCREEN -> BuildConfig.DUAL_SCREEN
                    SOUND_3D -> BuildConfig.SOUND_3D
                }
            }
    }
}
