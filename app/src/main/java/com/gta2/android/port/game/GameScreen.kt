package com.gta2.android.port.game

import com.gta2.android.port.rendering.FrameCap

/**
 * What a frame showed, and how often such frames have something new; matches GameScreen in
 * src/android/port/game/game_jni.cpp.
 */
enum class GameScreen(val id: Int, val cap: FrameCap) {
    /** Play draws on every refresh (interpolated between logic steps). */
    PLAY(0, FrameCap.Uncapped),

    /** The menus step every 33 ms and draw nothing in between. */
    MENUS(1, FrameCap.Fps(30));

    companion object {
        /** Ids are the ordinals, so a frame's lookup is an index (no search, no allocation). */
        fun fromId(id: Int): GameScreen =
            checkNotNull(entries.getOrNull(id)?.takeIf { it.id == id }) { "unknown game screen id $id" }
    }
}
