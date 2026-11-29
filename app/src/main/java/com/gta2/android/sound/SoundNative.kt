package com.gta2.android.sound

import com.gta2.android.common.NativeLibrary

/** Master volume; bound by port/sound/sound_jni.cpp. */
internal object SoundNative {
    init {
        NativeLibrary.load()
    }

    external fun setMasterVolume(volume: Int)
}
