package com.gta2.android.port.controls

/** The controls slice's facade for the host: dropping held input, and the control mode the game is in. */
internal object Controls {
    /** Releases every key and the stick, dropping queued input. Game thread (post it with GameThread.post). */
    fun releaseAllKeys() = ControlsNative.releaseAllKeys()

    /** Called on the game's thread when the game switches between menus, text entry, on foot and in a car. */
    @Volatile var controlModeListener: ((ControlMode) -> Unit)? = null
}
