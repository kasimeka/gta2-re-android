package com.gta2.android.mods.radar

/** Whether the radar (a minimap with the HUD's arrows) shows; [id] is what port/mods/radar reads. */
enum class RadarMode(val id: Int) {
    /** The original HUD. */
    HIDDEN(0),
    SHOWN(1);

    companion object {
        fun of(shown: Boolean): RadarMode = if (shown) SHOWN else HIDDEN
    }
}
