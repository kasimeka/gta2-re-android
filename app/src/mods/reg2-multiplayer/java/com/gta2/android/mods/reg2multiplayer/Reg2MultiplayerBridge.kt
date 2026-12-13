package com.gta2.android.mods.reg2multiplayer

import android.os.Handler
import android.os.Looper

/** Thin JNI facade over the C++ reg2_net/ENet session. */
object Reg2MultiplayerBridge {
    init {
        System.loadLibrary("gta2native")
    }

    private val main = Handler(Looper.getMainLooper())
    private var listener: ((LobbyEvent) -> Unit)? = null

    fun setListener(onEvent: ((LobbyEvent) -> Unit)?) {
        listener = onEvent
    }

    fun host(port: Port, name: PlayerName) {
        nativeHost(port.value, name.value)
    }

    fun join(endpoint: Endpoint, name: PlayerName) {
        nativeJoin(endpoint.host, endpoint.port.value, name.value)
    }

    fun leave() {
        nativeLeave()
    }

    fun startMatch() {
        nativeStartMatch()
    }

    @JvmStatic
    fun onNativeState(kind: Int, port: Int, host: String, isHost: Boolean, peerNames: Array<String>) {
        val parsedPeers =
            peerNames.mapIndexedNotNull { idx, raw ->
                PlayerName.parse(raw)?.let { Peer(idx, it) }
            }
        val event =
            when (kind) {
                EVENT_HOST_STARTED ->
                    LobbyEvent.HostStarted(
                        Port.parse(port.toString()) ?: Port.DEFAULT,
                        parsedPeers.firstOrNull() ?: Peer(0, PlayerName.DEFAULT),
                    )
                EVENT_JOINED ->
                    LobbyEvent.Joined(
                        Endpoint(host, Port.parse(port.toString()) ?: Port.DEFAULT),
                        parsedPeers,
                        isHost,
                    )
                EVENT_PEERS_UPDATED -> LobbyEvent.PeersUpdated(parsedPeers)
                EVENT_FAILED -> LobbyEvent.Failed(DisconnectReason.DISCONNECTED)
                else -> LobbyEvent.Left
            }
        main.post { listener?.invoke(event) }
    }

    private const val EVENT_HOST_STARTED = 1
    private const val EVENT_JOINED = 2
    private const val EVENT_PEERS_UPDATED = 3
    private const val EVENT_FAILED = 4

    private external fun nativeHost(port: Int, playerName: String)
    private external fun nativeJoin(host: String, port: Int, playerName: String)
    private external fun nativeLeave()
    private external fun nativeStartMatch()
}
