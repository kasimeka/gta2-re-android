package com.gta2.android.mods.reg2multiplayer

import android.os.Handler
import android.os.Looper
import com.gta2.android.port.controls.ControlsNative
import com.gta2.android.port.controls.GameKey
import com.gta2.android.port.controls.TextKeys

/**
 * Types a chat line into the game as its keyboard would: F10 opens the game's chat, a key per character, Return sends
 * it. A network game carries one key press a tick to the server, whose game types the line and sends it to everyone, so
 * the keys go a tick apart.
 */
internal object Reg2ChatTyper {
    // Just over a 33 ms tick: no two presses in one
    private const val KEY_GAP_MS = 40L
    // The game's chat line holds 79 characters
    private const val MAX_CHARS = 79

    private val main = Handler(Looper.getMainLooper())

    /** Presses for [text]; characters the game's keyboard can't type are left out. */
    fun type(text: String) {
        val chars = text.take(MAX_CHARS).mapNotNull { c -> TextKeys.forChar(c)?.let { it to c } }
        val presses = listOf(GameKey.F10 to null) + chars + listOf(GameKey.RETURN to null)
        presses.forEachIndexed { i, (key, typed) ->
            main.postDelayed(
                {
                    typed?.let { Reg2MultiplayerBridge.noteTyped(key.dik, it.code) }
                    ControlsNative.tap(key)
                },
                i * KEY_GAP_MS,
            )
        }
    }
}
