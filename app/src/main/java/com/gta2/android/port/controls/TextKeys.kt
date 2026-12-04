package com.gta2.android.port.controls

/**
 * The keyboard key that types a character, for the game's text entry: it reads DirectInput scan codes (US layout) and
 * turns them into characters itself (Frontend::HandlePlayerNameTyping), so typed text goes in as key presses.
 */
internal object TextKeys {
    private const val ASCII_LIMIT = 128
    private const val TYPED = "QWERTYUIOPASDFGHJKLZXCVBNM1234567890 "

    // Indexed by character code; the game's keyboard types only ASCII.
    private val byChar =
        arrayOfNulls<GameKey>(ASCII_LIMIT).also { table ->
            TYPED.forEach { c -> table[c.code] = GameKey.entries.single { it.ch == c.code } }
        }

    /** The key for a typed character (case-insensitive); null for one the game's keyboard has no key for. */
    fun forChar(c: Char): GameKey? = byChar.getOrNull(c.uppercaseChar().code)
}
