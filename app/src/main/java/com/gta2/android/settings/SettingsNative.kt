package com.gta2.android.settings

import com.gta2.android.common.NativeLibrary

/** Game options written to the game's registry; bound by port/settings/settings_jni.cpp. */
internal object SettingsNative {
    init {
        NativeLibrary.load()
    }

    external fun applyGameOptions(
        lighting: Int,
        explodingScores: Int,
        maxFrameRate: Int,
        showPlayerNames: Int,
        textSpeed: Int,
        gamma: Int,
        sfxVol: Int,
        cdVol: Int,
        do3dSound: Int,
        playMovie: Int
    )

    /** The game's frontend asked for the settings screen. */
    @Volatile
    var openGameSettingsListener: (() -> Unit)? = null

    @JvmStatic
    fun onOpenGameSettings() {
        openGameSettingsListener?.invoke()
    }
}
