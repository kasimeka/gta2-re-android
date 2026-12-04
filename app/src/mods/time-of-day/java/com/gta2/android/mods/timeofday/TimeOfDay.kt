package com.gta2.android.mods.timeofday

/** How the light goes over the day; [id] is what src/mods/time-of-day reads. */
enum class TimeOfDay(val id: Int) {
    /** Through a 12-minute day; the game's dusk lamps light up at night. */
    CYCLE(0),

    /** The game's own dusk, its lamps lit. */
    DUSK(1),

    /** Full daylight. */
    NOON(2);

    companion object {
        fun fromId(id: Int): TimeOfDay? = entries.firstOrNull { it.id == id }
    }
}
