package com.gta2.android.common

/** Loads libgta2native once; its JNI_OnLoad binds every slice's natives. Each `*Native` object calls this first. */
internal object NativeLibrary {
    init {
        System.loadLibrary("gta2native")
    }

    fun load() = Unit
}
