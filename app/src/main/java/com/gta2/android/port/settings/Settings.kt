package com.gta2.android.port.settings

import com.gta2.android.common.NativeLibrary

/** The options the game itself keeps in its registry. */
internal data class GameOptions(
    val explodingScores: Boolean,
    val maxFrameRate: Boolean,
    val showPlayerNames: Boolean,
    val textSpeed: Int,
    val gamma: Int,
    val sfxVolume: Int,
    val musicVolume: Int,
    val do3dSound: Boolean,
    val language: LanguageSetup,
)

/** The settings slice's facade on the native side: game options written to the game's registry. */
internal object Settings {
    /** Game thread. */
    fun applyGameOptions(options: GameOptions) =
        SettingsNative.applyGameOptions(
            explodingScores = options.explodingScores,
            maxFrameRate = options.maxFrameRate,
            showPlayerNames = options.showPlayerNames,
            textSpeed = options.textSpeed,
            gamma = options.gamma,
            sfxVolume = options.sfxVolume,
            musicVolume = options.musicVolume,
            do3dSound = options.do3dSound,
            language = options.language.language.letter,
            keyboardLayout = options.language.keyboard.languageId,
        )

    /** The game's frontend asked for the settings screen; called on the game's thread. */
    @Volatile var openGameSettingsListener: (() -> Unit)? = null
}

/** Bound by src/android/port/settings/settings_jni.cpp. */
private object SettingsNative {
    init {
        NativeLibrary.load()
    }

    /** Numbers within [SettingLimits], a GameLanguage letter and a KeyboardLayout id; native asserts them. */
    @Suppress("LongParameterList") // JNI: one plain value per game option
    external fun applyGameOptions(
        explodingScores: Boolean,
        maxFrameRate: Boolean,
        showPlayerNames: Boolean,
        textSpeed: Int,
        gamma: Int,
        sfxVolume: Int,
        musicVolume: Int,
        do3dSound: Boolean,
        language: Char,
        keyboardLayout: Int,
    )

    @JvmStatic
    fun onOpenGameSettings() {
        Settings.openGameSettingsListener?.invoke()
    }
}
