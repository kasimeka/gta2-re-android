package com.gta2.android.port.controls

import android.content.Context
import android.text.InputType
import android.view.KeyEvent
import android.view.View
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager

/**
 * An invisible view the system keyboard types into while the game asks for text (a new player's name, a password). Each
 * character goes to the game as the key that types it (TextKeys); backspace and Done as their keys.
 */
// Only ever created in code, never inflated from XML.
@Suppress("ViewConstructor")
internal class TextEntryInput(context: Context) : View(context) {
    init {
        isFocusable = true
        isFocusableInTouchMode = true
    }

    /** Shows the system keyboard. */
    fun show() {
        val ime = context.getSystemService(InputMethodManager::class.java) ?: return
        requestFocus()
        ime.showSoftInput(this, 0)
    }

    fun hide() {
        val ime = context.getSystemService(InputMethodManager::class.java) ?: return
        ime.hideSoftInputFromWindow(windowToken, 0)
        clearFocus()
    }

    override fun onCheckIsTextEditor(): Boolean = true

    override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection {
        outAttrs.inputType =
            InputType.TYPE_CLASS_TEXT or
                InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS or
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS or
                InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
        outAttrs.imeOptions =
            EditorInfo.IME_ACTION_DONE or EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN
        return object : BaseInputConnection(this, false) {
            override fun commitText(text: CharSequence?, newCursorPosition: Int): Boolean {
                if (text != null) {
                    for (i in text.indices) TextKeys.forChar(text[i])?.let(ControlsNative::tap)
                }
                return true
            }

            override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                repeat(beforeLength.coerceAtLeast(1)) { ControlsNative.tap(GameKey.BACKSPACE) }
                return true
            }

            override fun sendKeyEvent(event: KeyEvent): Boolean {
                if (event.action != KeyEvent.ACTION_DOWN) return true
                when (event.keyCode) {
                    KeyEvent.KEYCODE_DEL -> ControlsNative.tap(GameKey.BACKSPACE)
                    KeyEvent.KEYCODE_ENTER -> ControlsNative.tap(GameKey.RETURN)
                    else -> {
                        val code = event.unicodeChar
                        if (code > 0) TextKeys.forChar(code.toChar())?.let(ControlsNative::tap)
                    }
                }
                return true
            }

            override fun performEditorAction(actionCode: Int): Boolean {
                ControlsNative.tap(GameKey.RETURN)
                return true
            }
        }
    }
}
