package com.gta2.android.port.settings

/** How the light goes over the day: one setting, sent to the game as its dusk switch and the port's cycle. */
enum class TimeOfDay(val id: Int) {
    /** Through a 12-minute day (dynamic lighting builds); the game's dusk lamps light up at night. */
    CYCLE(0),

    /** The game's own dusk, its lamps lit. */
    DUSK(1),

    /** Full daylight. */
    NOON(2);

    val dusk: Boolean
        get() = this != NOON

    companion object {
        fun fromId(id: Int): TimeOfDay? = entries.firstOrNull { it.id == id }
    }
}
