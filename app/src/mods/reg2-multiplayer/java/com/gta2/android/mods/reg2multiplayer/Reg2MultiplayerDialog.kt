package com.gta2.android.mods.reg2multiplayer

import android.app.AlertDialog
import android.content.Context
import android.text.InputType
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView
import androidx.core.content.edit
import com.gta2.android.R
import java.util.Locale

/** Imperative UI shell for the reG2 Protocol Multiplayer lobby dialog. */
class Reg2MultiplayerDialog(private val context: Context, private val onJoined: () -> Unit = {}) {
    private val prefs = context.getSharedPreferences("reg2_multiplayer", Context.MODE_PRIVATE)
    private var state: LobbyState = LobbyState.Idle

    private val nameInput =
        EditText(context).apply {
            hint = "Player name"
            setText(prefs.getString("name", PlayerName.DEFAULT.value) ?: PlayerName.DEFAULT.value)
            maxLines = 1
        }
    private val hostInput =
        EditText(context).apply {
            hint = "Host IP (e.g. 37.120.165.27)"
            setText(prefs.getString("host", Endpoint.DEFAULT_HOST) ?: Endpoint.DEFAULT_HOST)
            maxLines = 1
        }
    private val portInput =
        EditText(context).apply {
            hint = "Port"
            setText(String.format(Locale.US, "%d", prefs.getInt("port", Port.DEFAULT_PORT)))
            inputType = InputType.TYPE_CLASS_NUMBER
            maxLines = 1
        }

    private val statusText = TextView(context).apply { textSize = 14f }
    private val peersText = TextView(context).apply { textSize = 13f }
    private val hostButton = Button(context).apply { text = context.getString(R.string.mp_host_game) }
    private val joinButton = Button(context).apply { text = context.getString(R.string.mp_join_game) }
    private val startButton = Button(context).apply { text = context.getString(R.string.mp_start_match) }
    private val leaveButton = Button(context).apply { text = context.getString(R.string.mp_leave) }

    fun show() {
        var dialog: AlertDialog? = null
        val view = buildView()
        dialog =
            AlertDialog.Builder(context)
                .setTitle(R.string.mp_title_reg2)
                .setView(view)
                .setNegativeButton(android.R.string.cancel, null)
                .show()
        onDialogJoined = { dialog.dismiss() }
    }

    private var onDialogJoined: (() -> Unit)? = null

    fun buildView(): View {
        val density = context.resources.displayMetrics.density
        val pad = (16 * density).toInt()
        val root =
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(pad, pad, pad, pad)
                layoutParams =
                    ViewGroup.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT,
                    )
            }

        root.addView(nameInput)
        root.addView(hostInput)
        root.addView(portInput)
        root.addView(
            LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                addView(hostButton)
                addView(joinButton)
            }
        )
        root.addView(statusText)
        root.addView(peersText)
        root.addView(
            LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                addView(startButton)
                addView(leaveButton)
            }
        )

        hostButton.setOnClickListener {
            val name = PlayerName.parse(nameInput.text.toString())
            val port = Port.parse(portInput.text.toString())
            if (name == null || port == null) {
                dispatch(LobbyEvent.Failed(DisconnectReason.INVALID_INPUT))
            } else {
                prefs.edit { putString("name", name.value).putInt("port", port.value) }
                Reg2MultiplayerBridge.host(port, name)
            }
        }
        joinButton.setOnClickListener {
            val name = PlayerName.parse(nameInput.text.toString())
            val endpoint = Endpoint.parse(hostInput.text.toString(), portInput.text.toString())
            if (name == null || endpoint == null) {
                dispatch(LobbyEvent.Failed(DisconnectReason.INVALID_INPUT))
            } else {
                prefs.edit {
                    putString("name", name.value)
                    putString("host", endpoint.host)
                    putInt("port", endpoint.port.value)
                }
                dispatch(LobbyEvent.ConnectStarted(endpoint))
                Reg2MultiplayerBridge.join(endpoint, name)
            }
        }
        startButton.setOnClickListener { Reg2MultiplayerBridge.startMatch() }
        leaveButton.setOnClickListener { Reg2MultiplayerBridge.leave() }

        Reg2MultiplayerBridge.setListener(::dispatch)
        render()
        return root
    }

    fun detach() {
        Reg2MultiplayerBridge.setListener(null)
    }

    private fun dispatch(event: LobbyEvent) {
        state = Reg2MultiplayerPolicy.transition(state, event)
        if (event is LobbyEvent.Joined) {
            onDialogJoined?.invoke()
            onJoined()
        }
        render()
    }

    private fun render() {
        when (val s = state) {
            LobbyState.Idle -> {
                statusText.text = context.getString(R.string.mp_status_not_connected)
                peersText.text = ""
                hostButton.isEnabled = true
                joinButton.isEnabled = true
                startButton.visibility = View.GONE
                leaveButton.visibility = View.GONE
            }
            is LobbyState.Hosting -> {
                statusText.text =
                    context.resources.getQuantityString(
                        R.plurals.mp_status_hosting,
                        s.players.size,
                        s.port.value,
                        s.players.size,
                    )
                peersText.text = s.players.joinToString("\n") { "• ${it.name.value}" }
                hostButton.isEnabled = false
                joinButton.isEnabled = false
                startButton.visibility = View.VISIBLE
                leaveButton.visibility = View.VISIBLE
            }
            is LobbyState.Connecting -> {
                statusText.text =
                    context.getString(R.string.mp_status_connecting, "${s.endpoint.host}:${s.endpoint.port.value}")
                peersText.text = ""
                hostButton.isEnabled = false
                joinButton.isEnabled = false
                startButton.visibility = View.GONE
                leaveButton.visibility = View.VISIBLE
            }
            is LobbyState.InLobby -> {
                statusText.text =
                    context.resources.getQuantityString(
                        R.plurals.mp_status_connected,
                        s.players.size,
                        "${s.players.size}/${Reg2MultiplayerPolicy.MAX_PLAYERS}",
                        s.players.size,
                    )
                peersText.text = s.players.joinToString("\n") { "• ${it.name.value}" }
                hostButton.isEnabled = false
                joinButton.isEnabled = false
                startButton.visibility = if (s.isHost) View.VISIBLE else View.GONE
                leaveButton.visibility = View.VISIBLE
            }
            is LobbyState.Failed -> {
                statusText.text = context.getString(R.string.mp_status_error, s.detail ?: s.reason.message)
                peersText.text = ""
                hostButton.isEnabled = true
                joinButton.isEnabled = true
                startButton.visibility = View.GONE
                leaveButton.visibility = View.GONE
            }
        }
    }
}
