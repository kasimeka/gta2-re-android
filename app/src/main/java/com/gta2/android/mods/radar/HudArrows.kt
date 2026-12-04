package com.gta2.android.mods.radar

/** Whether the game's own arrows draw while the radar shows their targets; [id] is what port/mods/radar reads. */
enum class HudArrows(val id: Int) {
    /** The original HUD. */
    SHOWN(0),
    HIDDEN(1);

    companion object {
        fun of(shown: Boolean): HudArrows = if (shown) SHOWN else HIDDEN
    }
}
