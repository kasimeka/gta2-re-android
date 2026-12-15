package com.gta2.android.common

import com.gta2.android.BuildConfig
import java.util.EnumSet

/** An optional slice (app/build.gradle.kts) whose absence the rest of the app works around. */
internal enum class Feature {
    DUAL_SCREEN,
    SOUND_3D,
    INTERPOLATION;

    companion object {
        /** The features this build has. */
        val BUILT: Set<Feature> =
            entries.filterTo(EnumSet.noneOf(Feature::class.java)) {
                when (it) {
                    DUAL_SCREEN -> BuildConfig.DUAL_SCREEN
                    SOUND_3D -> BuildConfig.SOUND_3D
                    INTERPOLATION -> BuildConfig.INTERPOLATION
                }
            }
    }
}
