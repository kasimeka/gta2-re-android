package com.gta2.android.sound3d

import com.gta2.android.common.NativeLibrary

/** 3D sound output layout; bound by port/sound3d/sound3d_jni.cpp. */
internal object Sound3dNative {
    init {
        NativeLibrary.load()
    }

    /** Mix in 5.1 for the system to spatialize (true) or in stereo (false). */
    external fun setSpatialized(on: Boolean)
}
