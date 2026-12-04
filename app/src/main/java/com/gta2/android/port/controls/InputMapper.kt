package com.gta2.android.port.controls

import android.view.KeyEvent

/** Maps Android KeyEvent codes (hardware keyboard + physical gamepads) to the game's keys. */
internal object InputMapper {
    // Indexed by Android key code; codes without a binding hold null.
    private val BY_KEY_CODE: Array<GameKey?> =
        arrayOfNulls<GameKey>(KeyEvent.getMaxKeyCode() + 1).also { table ->
            fun bind(key: GameKey, vararg keyCodes: Int) = keyCodes.forEach { table[it] = key }

            // Movement: D-pad + WASD
            bind(GameKey.UP, KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_W)
            bind(GameKey.DOWN, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_S)
            bind(GameKey.LEFT, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_A)
            bind(GameKey.RIGHT, KeyEvent.KEYCODE_DPAD_RIGHT, KeyEvent.KEYCODE_D)

            // Attack / Shoot
            bind(
                GameKey.LCONTROL,
                KeyEvent.KEYCODE_CTRL_LEFT,
                KeyEvent.KEYCODE_CTRL_RIGHT,
                KeyEvent.KEYCODE_L,
                KeyEvent.KEYCODE_BUTTON_A,
                KeyEvent.KEYCODE_BUTTON_R2,
            )

            // Enter / Exit Car + Menu Confirm
            bind(
                GameKey.RETURN,
                KeyEvent.KEYCODE_ENTER,
                KeyEvent.KEYCODE_NUMPAD_ENTER,
                KeyEvent.KEYCODE_F,
                KeyEvent.KEYCODE_BUTTON_Y,
            )

            // Jump / Handbrake
            bind(GameKey.SPACE, KeyEvent.KEYCODE_SPACE, KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_BUTTON_L2)

            // Prev / Next Weapon
            bind(GameKey.Z, KeyEvent.KEYCODE_Z, KeyEvent.KEYCODE_J, KeyEvent.KEYCODE_BUTTON_L1)
            bind(GameKey.X, KeyEvent.KEYCODE_X, KeyEvent.KEYCODE_K, KeyEvent.KEYCODE_BUTTON_R1)

            // Horn / Special / Burp-Fart
            bind(GameKey.TAB, KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_I, KeyEvent.KEYCODE_BUTTON_B)
            bind(GameKey.LSHIFT, KeyEvent.KEYCODE_SHIFT_LEFT, KeyEvent.KEYCODE_SHIFT_RIGHT, KeyEvent.KEYCODE_O)

            // Pause / Back
            bind(GameKey.ESCAPE, KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_BUTTON_SELECT)
            bind(GameKey.F6, KeyEvent.KEYCODE_F6, KeyEvent.KEYCODE_P)
        }

    fun mapAndroidKey(keyCode: Int): GameKey? = BY_KEY_CODE.getOrNull(keyCode)
}
