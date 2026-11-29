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

    private val ANDROID_KEY_MAP: Map<Int, KeyBinding> = mapOf(
        // Movement: D-pad + WASD
        KeyEvent.KEYCODE_DPAD_UP to KeyBinding(DIK_UP, 0x26),
        KeyEvent.KEYCODE_W to KeyBinding(DIK_UP, 0x26),
        KeyEvent.KEYCODE_DPAD_DOWN to KeyBinding(DIK_DOWN, 0x28),
        KeyEvent.KEYCODE_S to KeyBinding(DIK_DOWN, 0x28),
        KeyEvent.KEYCODE_DPAD_LEFT to KeyBinding(DIK_LEFT, 0x25),
        KeyEvent.KEYCODE_A to KeyBinding(DIK_LEFT, 0x25),
        KeyEvent.KEYCODE_DPAD_RIGHT to KeyBinding(DIK_RIGHT, 0x27),
        KeyEvent.KEYCODE_D to KeyBinding(DIK_RIGHT, 0x27),

        // Attack / Shoot
        KeyEvent.KEYCODE_CTRL_LEFT to KeyBinding(DIK_LCONTROL, 0x11),
        KeyEvent.KEYCODE_CTRL_RIGHT to KeyBinding(DIK_LCONTROL, 0x11),
        KeyEvent.KEYCODE_L to KeyBinding(DIK_LCONTROL, 0x11),
        KeyEvent.KEYCODE_BUTTON_A to KeyBinding(DIK_LCONTROL, 0x11),
        KeyEvent.KEYCODE_BUTTON_R2 to KeyBinding(DIK_LCONTROL, 0x11),

        // Enter / Exit Car + Menu Confirm
        KeyEvent.KEYCODE_ENTER to KeyBinding(DIK_RETURN, 0x0D, 13),
        KeyEvent.KEYCODE_NUMPAD_ENTER to KeyBinding(DIK_RETURN, 0x0D, 13),
        KeyEvent.KEYCODE_F to KeyBinding(DIK_RETURN, 0x0D, 13),
        KeyEvent.KEYCODE_BUTTON_Y to KeyBinding(DIK_RETURN, 0x0D, 13),

        // Jump / Handbrake
        KeyEvent.KEYCODE_SPACE to KeyBinding(DIK_SPACE, 0x20, 32),
        KeyEvent.KEYCODE_BUTTON_X to KeyBinding(DIK_SPACE, 0x20, 32),
        KeyEvent.KEYCODE_BUTTON_L2 to KeyBinding(DIK_SPACE, 0x20, 32),

        // Prev / Next Weapon
        KeyEvent.KEYCODE_Z to KeyBinding(DIK_Z, 0x5A, 'z'.code),
        KeyEvent.KEYCODE_J to KeyBinding(DIK_Z, 0x5A, 'z'.code),
        KeyEvent.KEYCODE_BUTTON_L1 to KeyBinding(DIK_Z, 0x5A, 'z'.code),
        KeyEvent.KEYCODE_X to KeyBinding(DIK_X, 0x58, 'x'.code),
        KeyEvent.KEYCODE_K to KeyBinding(DIK_X, 0x58, 'x'.code),
        KeyEvent.KEYCODE_BUTTON_R1 to KeyBinding(DIK_X, 0x58, 'x'.code),

        // Horn / Special / Burp-Fart
        KeyEvent.KEYCODE_TAB to KeyBinding(DIK_TAB, 0x09, 9),
        KeyEvent.KEYCODE_I to KeyBinding(DIK_TAB, 0x09, 9),
        KeyEvent.KEYCODE_BUTTON_B to KeyBinding(DIK_TAB, 0x09, 9),
        KeyEvent.KEYCODE_SHIFT_LEFT to KeyBinding(DIK_LSHIFT, 0x10),
        KeyEvent.KEYCODE_SHIFT_RIGHT to KeyBinding(DIK_LSHIFT, 0x10),
        KeyEvent.KEYCODE_O to KeyBinding(DIK_LSHIFT, 0x10),

        // Pause / Back
        KeyEvent.KEYCODE_ESCAPE to KeyBinding(DIK_ESCAPE, 0x1B, 27),
        KeyEvent.KEYCODE_BUTTON_START to KeyBinding(DIK_ESCAPE, 0x1B, 27),
        KeyEvent.KEYCODE_BUTTON_SELECT to KeyBinding(DIK_ESCAPE, 0x1B, 27),
        KeyEvent.KEYCODE_F6 to KeyBinding(DIK_F6, 0x75),
        KeyEvent.KEYCODE_P to KeyBinding(DIK_F6, 0x75)
    )

    fun mapAndroidKey(keyCode: Int): KeyBinding? = ANDROID_KEY_MAP[keyCode]
}
