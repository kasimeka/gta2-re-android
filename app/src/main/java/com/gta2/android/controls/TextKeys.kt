package com.gta2.android.controls

/**
 * The keyboard key that types a character, for the game's text entry: it reads DirectInput scan codes (US layout) and
 * turns them into characters itself (Frontend::HandlePlayerNameTyping), so typed text goes in as key presses.
 */
internal object TextKeys {
    private const val DIK_BACKSPACE = 0x0E
    private const val VK_BACK = 0x08
    private const val ASCII_LIMIT = 128

    private val letterRows = listOf(
        "QWERTYUIOP" to 0x10,
        "ASDFGHJKL" to 0x1E,
        "ZXCVBNM" to 0x2C
    )

    // Indexed by character code; the game's keyboard types only ASCII.
    private val byChar = arrayOfNulls<InputMapper.KeyBinding>(ASCII_LIMIT).also { table ->
        letterRows.forEach { (row, firstDik) ->
            row.forEachIndexed { i, c -> table[c.code] = InputMapper.KeyBinding(firstDik + i, c.code, c.code) }
        }
        // Scan codes 0x02..0x0B are 1..9 then 0.
        "1234567890".forEachIndexed { i, c -> table[c.code] = InputMapper.KeyBinding(0x02 + i, c.code, c.code) }
        table[' '.code] = InputMapper.KeyBinding(InputMapper.DIK_SPACE, 0x20, ' '.code)
    }

    /** The key for a typed character (case-insensitive); null for one the game's keyboard has no key for. */
    fun forChar(c: Char): InputMapper.KeyBinding? = byChar.getOrNull(c.uppercaseChar().code)

    val backspace = InputMapper.KeyBinding(DIK_BACKSPACE, VK_BACK, VK_BACK)
    val enter = InputMapper.KeyBinding(InputMapper.DIK_RETURN, 0x0D, 13)
}
