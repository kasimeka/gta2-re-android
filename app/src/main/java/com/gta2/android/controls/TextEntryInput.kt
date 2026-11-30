package com.gta2.android.controls

import android.content.Context
import android.text.InputType
import android.view.KeyEvent
import android.view.View
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager

/**
 * An invisible view the system keyboard types into while the game asks for text (a new player's name, a password).
 * Each character goes to the game as the key that types it (TextKeys); backspace and Done as their keys.
 */
// Only ever created in code, never inflated from XML.
@Suppress("ViewConstructor")
internal class TextEntryInput(context: Context, private val onKey: (InputMapper.KeyBinding) -> Unit) : View(context) {
    init {
        isFocusable = true
        isFocusableInTouchMode = true
    }

    /** Shows or hides the system keyboard. */
    fun setActive(active: Boolean) {
        val ime = context.getSystemService(InputMethodManager::class.java) ?: return
        if (active) {
            requestFocus()
            ime.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT)
        } else {
            ime.hideSoftInputFromWindow(windowToken, 0)
            clearFocus()
        }
    }

    override fun onCheckIsTextEditor(): Boolean = true

    override fun onCreateInputConnection(outAttrs: EditorInfo): InputConnection {
        outAttrs.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS or
            InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS or InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
        outAttrs.imeOptions = EditorInfo.IME_ACTION_DONE or EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN
        return object : BaseInputConnection(this, false) {
            override fun commitText(text: CharSequence?, newCursorPosition: Int): Boolean {
                if (text != null) {
                    for (i in text.indices) TextKeys.forChar(text[i])?.let(onKey)
                }
                return true
            }

            override fun deleteSurroundingText(beforeLength: Int, afterLength: Int): Boolean {
                repeat(beforeLength.coerceAtLeast(1)) { onKey(TextKeys.backspace) }
                return true
            }

            override fun sendKeyEvent(event: KeyEvent): Boolean {
                if (event.action != KeyEvent.ACTION_DOWN) return true
                when (event.keyCode) {
                    KeyEvent.KEYCODE_DEL -> onKey(TextKeys.backspace)
                    KeyEvent.KEYCODE_ENTER -> onKey(TextKeys.enter)
                    else -> {
                        val code = event.unicodeChar
                        if (code > 0) TextKeys.forChar(code.toChar())?.let(onKey)
                    }
                }
                return true
            }

            override fun performEditorAction(actionCode: Int): Boolean {
                onKey(TextKeys.enter)
                return true
            }
        }
    }
}
