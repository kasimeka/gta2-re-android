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
        duskLighting = options.duskLighting,
        explodingScores = options.explodingScores,
        maxFrameRate = options.maxFrameRate,
        showPlayerNames = options.showPlayerNames,
        textSpeed = options.textSpeed,
        gamma = options.gamma,
        sfxVolume = options.sfxVolume,
        musicVolume = options.musicVolume,
        do3dSound = options.do3dSound,
        playIntroMovie = options.playIntroMovie
    )

    /** Numbers within [SettingLimits]; native asserts the ranges. */
    private external fun applyGameOptions(
        duskLighting: Boolean,
        explodingScores: Boolean,
        maxFrameRate: Boolean,
        showPlayerNames: Boolean,
        textSpeed: Int,
        gamma: Int,
        sfxVolume: Int,
        musicVolume: Int,
        do3dSound: Boolean,
        playIntroMovie: Boolean
    )

    /** The game's frontend asked for the settings screen. */
    @Volatile
    var openGameSettingsListener: (() -> Unit)? = null

    @JvmStatic
    fun onOpenGameSettings() {
        openGameSettingsListener?.invoke()
    }
}
