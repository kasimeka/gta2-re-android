package com.gta2.android.sound3d

/** Built instead of the sound3d slice when it is compiled out (`-Pgta2.sound3d=false`): the game keeps its 2D sound. */
internal object Sound3dNative {
    fun setSpatialized(on: Boolean) = Unit
}
