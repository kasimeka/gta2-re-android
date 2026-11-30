package com.gta2.android.controls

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

    data class KeyBinding(val dik: Int, val vk: Int, val ch: Int = 0)

    // Indexed by Android key code; codes without a binding hold null.
    private val BY_KEY_CODE: Array<KeyBinding?> = arrayOfNulls<KeyBinding>(KeyEvent.getMaxKeyCode() + 1).also { table ->
        fun bind(binding: KeyBinding, vararg keyCodes: Int) = keyCodes.forEach { table[it] = binding }

        // Movement: D-pad + WASD
        bind(KeyBinding(DIK_UP, 0x26), KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_W)
        bind(KeyBinding(DIK_DOWN, 0x28), KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_S)
        bind(KeyBinding(DIK_LEFT, 0x25), KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_A)
        bind(KeyBinding(DIK_RIGHT, 0x27), KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_D)

        // Attack / Shoot
        bind(
            KeyBinding(DIK_LCONTROL, 0x11),
            KeyEvent.KEYCODE_CTRL_LEFT, KeyEvent.KEYCODE_CTRL_RIGHT, KeyEvent.KEYCODE_L,
            KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_BUTTON_R2
        )

        // Enter / Exit Car + Menu Confirm
        bind(
            KeyBinding(DIK_RETURN, 0x0D, 13),
            KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER, KeyEvent.KEYCODE_F, KeyEvent.KEYCODE_BUTTON_Y
        )

        // Jump / Handbrake
        bind(KeyBinding(DIK_SPACE, 0x20, 32), KeyEvent.KEYCODE_SPACE, KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_BUTTON_L2)

        // Prev / Next Weapon
        bind(KeyBinding(DIK_Z, 0x5A, 'z'.code), KeyEvent.KEYCODE_Z, KeyEvent.KEYCODE_J, KeyEvent.KEYCODE_BUTTON_L1)
        bind(KeyBinding(DIK_X, 0x58, 'x'.code), KeyEvent.KEYCODE_X, KeyEvent.KEYCODE_K, KeyEvent.KEYCODE_BUTTON_R1)

        // Horn / Special / Burp-Fart
        bind(KeyBinding(DIK_TAB, 0x09, 9), KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_I, KeyEvent.KEYCODE_BUTTON_B)
        bind(KeyBinding(DIK_LSHIFT, 0x10), KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_SHIFT_RIGHT, KeyEvent.KEYCODE_O)

        // Pause / Back
        bind(
            KeyBinding(DIK_ESCAPE, 0x1B, 27),
            KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_BUTTON_SELECT
        )
        bind(KeyBinding(DIK_F6, 0x75), KeyEvent.KEYCODE_F6, KeyEvent.KEYCODE_P)
    }

    fun mapAndroidKey(keyCode: Int): KeyBinding? = BY_KEY_CODE.getOrNull(keyCode)
}
