package com.gta2.android.mods.reg2multiplayer

import android.content.Context
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.KeyEvent
import android.view.View
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputMethodManager
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import com.gta2.android.R
import com.gta2.android.port.settings.ModSlice

/**
 * In-game MP overlay controller:
 * - Single-tap MP button toggles the native scoreboard + scrollable/zoomable map.
 * - During active MP gameplay (when MP pause/map overlay is closed), shows a compact translucent CHAT button beside the
 *   chat area (right of the small radar). Tapping it highlights an inline Minecraft-style input rectangle right below
 *   the chat messages and pops up the keyboard.
 */
internal class Reg2ScoreboardOverlay(private val context: Context) : ModSlice.ScoreboardOverlay {
    private val main = Handler(Looper.getMainLooper())
    private val imm = context.getSystemService(Context.INPUT_METHOD_SERVICE) as InputMethodManager
    private var active = false
    private var open = false
    private var chatTyping = false
    private var onActiveChanged: ((Boolean) -> Unit)? = null

    private val density = context.resources.displayMetrics.density
    private val screenW = context.resources.displayMetrics.widthPixels
    private val screenH = context.resources.displayMetrics.heightPixels

    private val container =
        FrameLayout(context).apply {
            layoutParams =
                FrameLayout.LayoutParams(
                    FrameLayout.LayoutParams.MATCH_PARENT,
                    FrameLayout.LayoutParams.MATCH_PARENT,
                )
        }

    private val chatPill: TextView =
        TextView(context).apply {
            text = context.getString(R.string.mp_chat)
            isAllCaps = true
            textSize = 11f
            setTextColor(Color.WHITE)
            setPadding(
                (10 * density).toInt(),
                (5 * density).toInt(),
                (10 * density).toInt(),
                (5 * density).toInt(),
            )
            background =
                GradientDrawable().apply {
                    setColor(0x6610141C)
                    setStroke((1 * density).toInt(), 0x80FFFFFF.toInt())
                    cornerRadius = 4 * density
                }
            visibility = View.GONE
            layoutParams =
                LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                )
            setOnClickListener {
                if (chatTyping) {
                    closeInlineChat()
                } else {
                    openInlineChat()
                }
            }
        }

    private val chatInput: EditText =
        EditText(context).apply {
            hint = context.getString(R.string.mp_chat_hint)
            setTextColor(Color.WHITE)
            setHintTextColor(0x99CCCCCC.toInt())
            textSize = 13f
            maxLines = 1
            isSingleLine = true
            imeOptions = EditorInfo.IME_ACTION_SEND or EditorInfo.IME_FLAG_NO_EXTRACT_UI
            setPadding(
                (8 * density).toInt(),
                (4 * density).toInt(),
                (8 * density).toInt(),
                (4 * density).toInt(),
            )
            background =
                GradientDrawable().apply {
                    setColor(0xB810141C.toInt())
                    setStroke((2 * density).toInt(), 0xEEFFD54F.toInt())
                    cornerRadius = 3 * density
                }
            visibility = View.GONE
            layoutParams =
                LinearLayout.LayoutParams(
                        0,
                        LinearLayout.LayoutParams.WRAP_CONTENT,
                        1f,
                    )
                    .apply {
                        marginEnd = (6 * density).toInt()
                    }
            setOnEditorActionListener { _, actionId, event ->
                val isSend =
                    actionId == EditorInfo.IME_ACTION_SEND ||
                        (event != null &&
                            event.keyCode == KeyEvent.KEYCODE_ENTER &&
                            event.action == KeyEvent.ACTION_DOWN)
                if (isSend) {
                    submitInlineChat()
                    true
                } else {
                    false
                }
            }
            setOnFocusChangeListener { _, hasFocus ->
                if (!hasFocus && chatTyping) {
                    closeInlineChat()
                }
            }
        }

    private val chatRow: LinearLayout =
        LinearLayout(context).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.END or Gravity.CENTER_VERTICAL
            val isPortrait = screenH > screenW
            val bottomOffset = if (isPortrait) (screenH * 0.455f).toInt() else (8 * density).toInt()
            layoutParams =
                FrameLayout.LayoutParams(
                        FrameLayout.LayoutParams.MATCH_PARENT,
                        FrameLayout.LayoutParams.WRAP_CONTENT,
                        Gravity.BOTTOM or Gravity.END,
                    )
                    .apply {
                        marginStart = (screenW * 0.27f).toInt()
                        marginEnd = (8 * density).toInt()
                        bottomMargin = bottomOffset
                    }
            addView(chatInput)
            addView(chatPill)
        }

    override val overlayView: View
        get() = container

    init {
        container.addView(chatRow)
        Reg2MultiplayerBridge.setSessionActiveListener { nowActive ->
            main.post {
                if (nowActive != active) {
                    active = nowActive
                    if (!active) {
                        if (open) {
                            open = false
                            Reg2MultiplayerBridge.setOverlayOpen(false)
                        }
                        closeInlineChat()
                    }
                    updateChatVisibility()
                    onActiveChanged?.invoke(active)
                }
            }
        }
    }

    override fun setOnActiveChanged(listener: (Boolean) -> Unit) {
        onActiveChanged = listener
        listener(active)
    }

    override fun toggle() {
        if (!active) return
        open = !open
        if (open) {
            closeInlineChat()
        }
        Reg2MultiplayerBridge.setOverlayOpen(open)
        updateChatVisibility()
    }

    private fun updateChatVisibility() {
        chatPill.visibility = if (active && !open) View.VISIBLE else View.GONE
        chatInput.visibility = if (active && !open && chatTyping) View.VISIBLE else View.GONE
    }

    private fun openInlineChat() {
        if (!active || open) return
        chatTyping = true
        updateChatVisibility()
        chatInput.requestFocus()
        chatInput.post { imm.showSoftInput(chatInput, 0) }
    }

    private fun submitInlineChat() {
        val msg = chatInput.text.toString()
        if (msg.isNotBlank()) {
            Reg2MultiplayerBridge.sendChat(msg)
        }
        closeInlineChat()
    }

    private fun closeInlineChat() {
        chatTyping = false
        chatInput.setText("")
        chatInput.clearFocus()
        imm.hideSoftInputFromWindow(chatInput.windowToken, 0)
        updateChatVisibility()
    }
}
