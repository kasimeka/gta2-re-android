package com.gta2.android.mods.reg2multiplayer

@JvmInline
value class Port private constructor(val value: Int) {
    companion object {
        const val DEFAULT_PORT = 27920
        private const val MIN_UNPRIVILEGED = 1024
        private const val MAX_PORT = 65535

        fun parse(raw: String): Port? {
            val parsed = raw.trim().toIntOrNull() ?: return null
            return if (parsed in MIN_UNPRIVILEGED..MAX_PORT) Port(parsed) else null
        }

        val DEFAULT = Port(DEFAULT_PORT)
    }
}

@JvmInline
value class PlayerName private constructor(val value: String) {
    companion object {
        const val MAX_LENGTH = 15
        val DEFAULT = PlayerName("Player")

        fun parse(raw: String): PlayerName? {
            val trimmed = raw.trim().take(MAX_LENGTH)
            return if (trimmed.isNotEmpty()) PlayerName(trimmed) else null
        }
    }
}

data class Endpoint(val host: String, val port: Port) {
    companion object {
        const val DEFAULT_HOST = "37.120.165.27"
        private const val MAX_HOST_LENGTH = 253

        fun parse(rawHost: String, rawPort: String): Endpoint? {
            val host = rawHost.trim()
            if (host.isEmpty() || host.length > MAX_HOST_LENGTH || host.any(Char::isWhitespace)) {
                return null
            }
            val port = Port.parse(rawPort) ?: return null
            return Endpoint(host, port)
        }
    }
}

data class Peer(val id: Int, val name: PlayerName)

enum class DisconnectReason(val message: String) {
    HOST_INIT_FAILED("Could not bind host port"),
    CONNECT_TIMEOUT("Connection timed out"),
    DISCONNECTED("Disconnected from host"),
    INVALID_INPUT("Enter a valid player name, host, and port (1024-65535)"),
}

sealed interface LobbyState {
    data object Idle : LobbyState

    data class Hosting(val port: Port, val players: List<Peer>) : LobbyState

    data class Connecting(val endpoint: Endpoint) : LobbyState

    data class InLobby(val endpoint: Endpoint, val players: List<Peer>, val isHost: Boolean) :
        LobbyState

    data class Failed(val reason: DisconnectReason, val detail: String? = null) : LobbyState
}

sealed interface LobbyEvent {
    data class HostStarted(val port: Port, val self: Peer) : LobbyEvent

    data class ConnectStarted(val endpoint: Endpoint) : LobbyEvent

    data class Joined(val endpoint: Endpoint, val players: List<Peer>, val isHost: Boolean) :
        LobbyEvent

    data class PeersUpdated(val players: List<Peer>) : LobbyEvent

    data class Failed(val reason: DisconnectReason, val detail: String? = null) : LobbyEvent

    data object Left : LobbyEvent
}

object MultiplayerPolicy {
    const val MAX_PLAYERS = 6

    fun transition(state: LobbyState, event: LobbyEvent): LobbyState =
        when (event) {
            is LobbyEvent.HostStarted ->
                LobbyState.Hosting(event.port, listOf(event.self))
            is LobbyEvent.ConnectStarted ->
                LobbyState.Connecting(event.endpoint)
            is LobbyEvent.Joined ->
                LobbyState.InLobby(event.endpoint, event.players.take(MAX_PLAYERS), event.isHost)
            is LobbyEvent.PeersUpdated ->
                when (state) {
                    is LobbyState.Hosting ->
                        state.copy(players = event.players.take(MAX_PLAYERS))
                    is LobbyState.InLobby ->
                        state.copy(players = event.players.take(MAX_PLAYERS))
                    else -> state
                }
            is LobbyEvent.Failed ->
                LobbyState.Failed(event.reason, event.detail)
            LobbyEvent.Left ->
                LobbyState.Idle
        }
}
