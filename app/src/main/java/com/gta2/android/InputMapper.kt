package com.gta2.android

import android.view.KeyEvent

/**
 * Maps Android KeyEvent codes (hardware keyboard + physical gamepads) to
 * DirectInput scan codes + Win32 VK codes used by GTA2.
 */
object InputMapper {
    // DirectInput scan codes (DIK_*)
    const val DIK_ESCAPE = 0x01
    const val DIK_1 = 0x02
    const val DIK_2 = 0x03
    const val DIK_3 = 0x04
    const val DIK_4 = 0x05
    const val DIK_5 = 0x06
    const val DIK_TAB = 0x0F
    const val DIK_RETURN = 0x1C
    const val DIK_LCONTROL = 0x1D
    const val DIK_LSHIFT = 0x2A
    const val DIK_Z = 0x2C
    const val DIK_X = 0x2D
    const val DIK_SPACE = 0x39
    const val DIK_F6 = 0x40
    const val DIK_UP = 0xC8
    const val DIK_LEFT = 0xCB
    const val DIK_RIGHT = 0xCD
    const val DIK_DOWN = 0xD0

    data class KeyMapping(val dik: Int, val vk: Int, val ch: Int = 0)

    fun mapAndroidKey(keyCode: Int): KeyMapping? = when (keyCode) {
        // Movement: D-pad + WASD
        KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_W -> KeyMapping(DIK_UP, 0x26)
        KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_S -> KeyMapping(DIK_DOWN, 0x28)
        KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_A -> KeyMapping(DIK_LEFT, 0x25)
        KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_D -> KeyMapping(DIK_RIGHT, 0x27)

        // Attack / Shoot
        KeyEvent.KEYCODE_CTRL_LEFT, KeyEvent.KEYCODE_CTRL_RIGHT,
        KeyEvent.KEYCODE_L, KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_R2 ->
            KeyMapping(DIK_LCONTROL, 0x11)

        // Enter / Exit Car + Menu Confirm
        KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER,
        KeyEvent.KEYCODE_F, KeyEvent.KEYCODE_BUTTON_Y ->
            KeyMapping(DIK_RETURN, 0x0D, 13)

        // Jump / Handbrake
        KeyEvent.KEYCODE_SPACE, KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_BUTTON_L2 ->
            KeyMapping(DIK_SPACE, 0x20, 32)

        // Prev / Next Weapon
        KeyEvent.KEYCODE_Z, KeyEvent.KEYCODE_J, KeyEvent.KEYCODE_BUTTON_L1 ->
            KeyMapping(DIK_Z, 0x5A, 'z'.code)
        KeyEvent.KEYCODE_X, KeyEvent.KEYCODE_K, KeyEvent.KEYCODE_BUTTON_R1 ->
            KeyMapping(DIK_X, 0x58, 'x'.code)

        // Horn / Special / Burp-Fart
        KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_I, KeyEvent.KEYCODE_BUTTON_B ->
            KeyMapping(DIK_TAB, 0x09, 9)
        KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_SHIFT_RIGHT, KeyEvent.KEYCODE_O ->
            KeyMapping(DIK_LSHIFT, 0x10)

        // Pause / Back
        KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_BUTTON_SELECT ->
            KeyMapping(DIK_ESCAPE, 0x1B, 27)
        KeyEvent.KEYCODE_F6, KeyEvent.KEYCODE_P ->
            KeyMapping(DIK_F6, 0x75)

        else -> null
    }
}
