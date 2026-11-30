package com.gta2.android.settings

import com.gta2.android.common.NativeLibrary

/** The options the game itself keeps in its registry. */
internal class GameOptions(
    val duskLighting: Boolean,
    val explodingScores: Boolean,
    val maxFrameRate: Boolean,
    val showPlayerNames: Boolean,
    val textSpeed: Int,
    val gamma: Int,
    val sfxVolume: Int,
    val musicVolume: Int,
    val do3dSound: Boolean,
    val playIntroMovie: Boolean
)

/** Game options written to the game's registry; bound by port/settings/settings_jni.cpp. */
internal object SettingsNative {
    init {
        NativeLibrary.load()
    }

    fun applyGameOptions(options: GameOptions) = applyGameOptions(
        lighting = options.duskLighting.toInt(),
        explodingScores = options.explodingScores.toInt(),
        maxFrameRate = options.maxFrameRate.toInt(),
        showPlayerNames = options.showPlayerNames.toInt(),
        textSpeed = options.textSpeed,
        gamma = options.gamma,
        sfxVol = options.sfxVolume,
        cdVol = options.musicVolume,
        do3dSound = options.do3dSound.toInt(),
        playMovie = options.playIntroMovie.toInt()
    )

    private fun Boolean.toInt(): Int = if (this) 1 else 0

    private external fun applyGameOptions(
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
