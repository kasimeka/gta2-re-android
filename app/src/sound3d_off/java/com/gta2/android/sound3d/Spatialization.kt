package com.gta2.android.sound3d

import android.content.Context

/** Built instead of the sound3d slice when it is compiled out: nothing is spatialized. */
internal object Spatialization {
    fun canSpatialize(context: Context): Boolean = false

    fun track(context: Context, onChange: () -> Unit): AutoCloseable = AutoCloseable {}
}
