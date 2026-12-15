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
 * - During active MP gameplay (when MP pause/map overlay is closed), shows a compact translucent CHAT button just above
 *   where the game's view ends, with the chat lines over it. Tapping it highlights an inline Minecraft-style input
 *   rectangle right below the chat lines and pops up the keyboard.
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
            addView(chatInput)
            addView(chatPill)
        }

    // The chat lines still showing (the game publishes them each frame), right above the input
    private val chatLog: TextView =
        TextView(context).apply {
            textSize = 13f
            setTextColor(Color.WHITE)
            setShadowLayer(2 * density, 0f, 0f, Color.BLACK)
            visibility = View.GONE
        }

    // The log over the input, just above where the game's view ends (the dual-screen HUD's top, or the screen's bottom)
    private val chatColumn: LinearLayout =
        LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams =
                FrameLayout.LayoutParams(
                        FrameLayout.LayoutParams.MATCH_PARENT,
                        FrameLayout.LayoutParams.WRAP_CONTENT,
                        Gravity.BOTTOM or Gravity.END,
                    )
                    .apply {
                        marginStart = (screenW * CHAT_LEFT_FRACTION).toInt()
                        marginEnd = (EDGE_DP * density).toInt()
                        bottomMargin = (EDGE_DP * density).toInt()
                    }
            addView(chatLog)
            addView(chatRow)
        }

    private val pollChat =
        object : Runnable {
            override fun run() {
                if (!active) return
                val text = Reg2ChatNative.chatText().trimEnd()
                if (text != chatLog.text.toString()) chatLog.text = text
                updateChatVisibility()
                main.postDelayed(this, CHAT_POLL_MS)
            }
        }

    override val overlayView: View
        get() = container

    init {
        container.addView(chatColumn)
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
                    if (active) main.post(pollChat)
                    onActiveChanged?.invoke(active)
                }
            }
        }
    }

    override fun setGameViewBottom(px: Float) {
        val params = chatColumn.layoutParams as FrameLayout.LayoutParams
        val margin = (container.height - px).toInt().coerceAtLeast(0) + (EDGE_DP * density).toInt()
        if (container.height > 0 && params.bottomMargin != margin) {
            params.bottomMargin = margin
            chatColumn.layoutParams = params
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
        chatLog.visibility = if (active && !open && chatLog.text.isNotEmpty()) View.VISIBLE else View.GONE
    }

    private companion object {
        // The chat leaves the left of the view to the radar and the HUD's left side
        const val CHAT_LEFT_FRACTION = 0.27f
        const val EDGE_DP = 8
        const val CHAT_POLL_MS = 250L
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
