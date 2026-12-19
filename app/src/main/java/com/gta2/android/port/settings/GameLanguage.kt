package com.gta2.android.port.settings

import java.io.File

/** The keyboard layouts the game has a data/keyboard file for, by their Windows language id. */
internal enum class KeyboardLayout(val languageId: Int, val file: String) {
    ENGLISH(0x0409, "eng_kb.cfg"),
    FRENCH(0x040C, "fre_kb.cfg"),
    GERMAN(0x0407, "ger_kb.cfg"),
    ITALIAN(0x0410, "ita_kb.cfg"),
    SPANISH(0x040A, "spa_kb.cfg"),
    RUSSIAN(0x0419, "rus_kb.cfg"),
}

/**
 * The game's languages: the letter of the text file the game reads (data/<letter>.gxt), the Android language that picks
 * it, the files it needs in the data folder, the keyboard its name entry types with, and its name in itself.
 */
internal enum class GameLanguage(
    val letter: Char,
    val androidLanguage: String,
    val files: List<String>,
    val keyboard: KeyboardLayout,
    val ownName: String,
) {
    ENGLISH('e', "en", listOf("e.gxt"), KeyboardLayout.ENGLISH, "English"),
    FRENCH('f', "fr", listOf("f.gxt"), KeyboardLayout.FRENCH, "Français"),
    GERMAN('g', "de", listOf("g.gxt"), KeyboardLayout.GERMAN, "Deutsch"),
    ITALIAN('i', "it", listOf("i.gxt"), KeyboardLayout.ITALIAN, "Italiano"),
    SPANISH('s', "es", listOf("s.gxt"), KeyboardLayout.SPANISH, "Español"),
    // Japanese draws its kanji from kanji.dat; the game has no Japanese keyboard file.
    JAPANESE('j', "ja", listOf("j.gxt", "kanji.dat"), KeyboardLayout.ENGLISH, "日本語"),
    RUSSIAN('r', "ru", listOf("r.gxt"), KeyboardLayout.RUSSIAN, "Русский");

    companion object {
        fun ofLetter(letter: Char): GameLanguage? = entries.find { it.letter == letter }

        fun ofAndroidLanguage(language: String): GameLanguage? = entries.find { it.androidLanguage == language }
    }
}

/** The language setting: the phone's, or one picked by hand. */
internal sealed interface LanguageChoice {
    data object MatchPhone : LanguageChoice

    data class Fixed(val language: GameLanguage) : LanguageChoice

    companion object {
        private const val MATCH_PHONE_ID = "phone"

        fun idOf(choice: LanguageChoice): String =
            when (choice) {
                MatchPhone -> MATCH_PHONE_ID
                is Fixed -> choice.language.letter.toString()
            }

        fun fromId(id: String): LanguageChoice? =
            if (id == MATCH_PHONE_ID) MatchPhone else id.singleOrNull()?.let(GameLanguage::ofLetter)?.let(::Fixed)
    }
}

/** The languages and keyboards whose files are in the game's data folder. */
internal data class InstalledLanguages(val languages: Set<GameLanguage>, val keyboards: Set<KeyboardLayout>) {
    companion object {
        private const val KEYBOARD_DIR = "keyboard"

        /** What [dataDir] holds, as far as [exists] can tell. */
        fun scan(dataDir: File, exists: (File) -> Boolean = File::isFile) =
            InstalledLanguages(
                languages =
                    GameLanguage.entries.filterTo(mutableSetOf()) { l -> l.files.all { exists(File(dataDir, it)) } },
                keyboards =
                    KeyboardLayout.entries.filterTo(mutableSetOf()) {
                        exists(File(dataDir, "$KEYBOARD_DIR/${it.file}"))
                    },
            )
    }
}

/** The language the game plays in and the keyboard its name entry types with. */
internal data class LanguageSetup(val language: GameLanguage, val keyboard: KeyboardLayout)

/**
 * What [choice] plays in on a phone set to [phone] (none when the game lacks the phone's language) with [installed]
 * data: the chosen language when its files are there, else English, else any installed language. The keyboard is the
 * language's when its file is there, else English.
 */
internal fun languageSetup(
    choice: LanguageChoice,
    phone: GameLanguage?,
    installed: InstalledLanguages,
): LanguageSetup {
    val wanted =
        when (choice) {
            LanguageChoice.MatchPhone -> phone
            is LanguageChoice.Fixed -> choice.language
        }
    val language =
        listOfNotNull(wanted, GameLanguage.ENGLISH).firstOrNull { it in installed.languages }
            ?: installed.languages.firstOrNull()
            ?: GameLanguage.ENGLISH
    val keyboard = language.keyboard.takeIf { it in installed.keyboards } ?: KeyboardLayout.ENGLISH
    return LanguageSetup(language, keyboard)
}
