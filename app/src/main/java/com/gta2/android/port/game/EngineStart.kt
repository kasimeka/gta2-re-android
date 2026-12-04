package com.gta2.android.port.game

/** How the engine's start went; matches EngineStartId in src/port/game/game.h. */
enum class EngineStart(val id: Int) {
    RUNNING(0),

    /** The game's data directory could not be entered. */
    NO_GAME_DIR(1),

    /** The game stopped before its loop began. */
    GAME_EXITED_EARLY(2);

    companion object {
        /** Ids are the ordinals, so the lookup is an index. */
        fun fromId(id: Int): EngineStart =
            checkNotNull(entries.getOrNull(id)?.takeIf { it.id == id }) { "unknown engine start id $id" }
    }
}
