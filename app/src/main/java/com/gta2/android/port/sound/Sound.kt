package com.gta2.android.port.sound

import com.gta2.android.common.NativeLibrary

/** The sound slice's facade. Game thread. */
internal object Sound {
    fun setMasterVolume(volume: Int) = SoundNative.setMasterVolume(volume)
}

/** Bound by src/android/port/sound/sound_jni.cpp. */
private object SoundNative {
    init {
        NativeLibrary.load()
    }

    external fun setMasterVolume(volume: Int)
}
