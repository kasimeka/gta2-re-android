package com.gta2.android.mods.birdseyecamera

/** How high the camera follows while driving; [id] is what src/mods/birds-eye-camera reads. */
enum class CameraHeight(val id: Int) {
    /** The original: the camera rises with driving speed. */
    RISING(0),

    /** Held zoomed out and centred on the player. */
    BIRDS_EYE(1);

    companion object {
        fun of(birdsEye: Boolean): CameraHeight = if (birdsEye) BIRDS_EYE else RISING
    }
}
