package com.gta2.android.port.controls

/**
 * Every key the controls send the game: its DirectInput scan code, Win32 VK code, and the character it types (sent as
 * WM_CHAR with a press; 0 for none). Text entry types US-layout keys the game turns into characters itself.
 */
internal enum class GameKey(val dik: Int, val vk: Int, val ch: Int) {
    UP(0xC8, 0x26, 0),
    DOWN(0xD0, 0x28, 0),
    LEFT(0xCB, 0x25, 0),
    RIGHT(0xCD, 0x27, 0),
    ESCAPE(0x01, 0x1B, 27),
    TAB(0x0F, 0x09, 9),
    RETURN(0x1C, 0x0D, 13),
    BACKSPACE(0x0E, 0x08, 0x08),
    LCONTROL(0x1D, 0x11, 0),
    LSHIFT(0x2A, 0x10, 0),
    SPACE(0x39, 0x20, ' '.code),
    F1(0x3B, 0x70, 0),
    F2(0x3C, 0x71, 0),
    F6(0x40, 0x75, 0),
    F10(0x44, 0x79, 0),

    // The weapon keys type lower case, the text-entry letters upper case.
    Z(0x2C, 0x5A, 'z'.code),
    X(0x2D, 0x58, 'x'.code),
    DIGIT_1(0x02, '1'),
    DIGIT_2(0x03, '2'),
    DIGIT_3(0x04, '3'),
    DIGIT_4(0x05, '4'),
    DIGIT_5(0x06, '5'),
    DIGIT_6(0x07, '6'),
    DIGIT_7(0x08, '7'),
    DIGIT_8(0x09, '8'),
    DIGIT_9(0x0A, '9'),
    DIGIT_0(0x0B, '0'),
    LETTER_Q(0x10, 'Q'),
    LETTER_W(0x11, 'W'),
    LETTER_E(0x12, 'E'),
    LETTER_R(0x13, 'R'),
    LETTER_T(0x14, 'T'),
    LETTER_Y(0x15, 'Y'),
    LETTER_U(0x16, 'U'),
    LETTER_I(0x17, 'I'),
    LETTER_O(0x18, 'O'),
    LETTER_P(0x19, 'P'),
    LETTER_A(0x1E, 'A'),
    LETTER_S(0x1F, 'S'),
    LETTER_D(0x20, 'D'),
    LETTER_F(0x21, 'F'),
    LETTER_G(0x22, 'G'),
    LETTER_H(0x23, 'H'),
    LETTER_J(0x24, 'J'),
    LETTER_K(0x25, 'K'),
    LETTER_L(0x26, 'L'),
    LETTER_Z(0x2C, 'Z'),
    LETTER_X(0x2D, 'X'),
    LETTER_C(0x2E, 'C'),
    LETTER_V(0x2F, 'V'),
    LETTER_B(0x30, 'B'),
    LETTER_N(0x31, 'N'),
    LETTER_M(0x32, 'M');

    /** A key whose VK code and character are both [typed]. */
    constructor(dik: Int, typed: Char) : this(dik, typed.code, typed.code)
}
