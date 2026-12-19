package com.gta2.android.port.controls

/**
 * Every key the controls send the game: its DirectInput scan code, Win32 VK code, and the character it types (sent as
 * WM_CHAR with a press; 0 for none). Typed text goes through ControlsNative.typeChar.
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

    // The weapon keys type lower case.
    Z(0x2C, 0x5A, 'z'.code),
    X(0x2D, 0x58, 'x'.code),
}
