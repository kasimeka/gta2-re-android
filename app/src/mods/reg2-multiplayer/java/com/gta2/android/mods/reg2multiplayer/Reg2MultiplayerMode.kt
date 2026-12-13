package com.gta2.android.mods.reg2multiplayer

/** Whether the reG2 protocol multiplayer mod is enabled. */
internal enum class Reg2MultiplayerMode {
    OFF,
    ON,
    ;

    companion object {
        fun of(enabled: Boolean): Reg2MultiplayerMode = if (enabled) ON else OFF
    }
}
