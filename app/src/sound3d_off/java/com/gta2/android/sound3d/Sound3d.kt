package com.gta2.android.sound3d

import android.content.Context

/** Built instead of the sound3d slice when it is compiled out (`-Pgta2.sound3d=false`): the game keeps its 2D sound. */
internal object Sound3d {
    fun canSpatialize(context: Context): Boolean = false

    fun track(context: Context, onChange: () -> Unit): AutoCloseable = AutoCloseable {}

    fun setSpatialized(on: Boolean) = Unit
}
