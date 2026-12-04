package com.gta2.android.port.controls

enum class ControlScheme(val id: Int) {
    CLASSIC(0),
    COMPACT(1);

    companion object {
        fun fromId(id: Int): ControlScheme? = entries.firstOrNull { it.id == id }
    }
}

/** Matches ControlMode in src/android/port/controls/controls_jni.cpp. */
enum class ControlMode(val id: Int) {
    MENU(0),
    ON_FOOT(1),
    IN_CAR(2),

    /** The frontend wants typed text (a new player's name, a password): the system keyboard is shown. */
    TEXT_ENTRY(3);

    companion object {
        fun fromId(id: Int): ControlMode? = entries.firstOrNull { it.id == id }
    }
}
