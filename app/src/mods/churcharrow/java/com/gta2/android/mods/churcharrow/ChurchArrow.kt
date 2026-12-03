package com.gta2.android.mods.churcharrow

import com.gta2.android.common.NativeLibrary

/** The church arrow slice's facade. Game thread, which places the arrow while updating the HUD. */
internal object ChurchArrow {
    fun setChurchArrow(mode: ChurchArrowMode) = ChurchArrowNative.setChurchArrow(mode.id)
}

/** Bound by port/android/mods/churcharrow. */
private object ChurchArrowNative {
    init {
        NativeLibrary.load()
    }

    external fun setChurchArrow(id: Int)
}
