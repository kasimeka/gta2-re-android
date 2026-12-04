package com.gta2.android.mods.churcharrow

/** Whether an extra HUD arrow points at the district's church; [id] is what src/mods/church-arrow reads. */
enum class ChurchArrowMode(val id: Int) {
    /** The original HUD. */
    HIDDEN(0),
    SHOWN(1);

    companion object {
        fun of(shown: Boolean): ChurchArrowMode = if (shown) SHOWN else HIDDEN
    }
}
