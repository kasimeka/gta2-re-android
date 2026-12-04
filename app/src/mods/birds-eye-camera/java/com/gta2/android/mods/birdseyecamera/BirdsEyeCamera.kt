package com.gta2.android.mods.birdseyecamera

import com.gta2.android.common.NativeLibrary

/** The bird's-eye camera slice's facade. Game thread, which reads the height while updating the camera. */
internal object BirdsEyeCamera {
    fun setCameraHeight(height: CameraHeight) = BirdsEyeCameraNative.setCameraHeight(height.id)
}

/** Bound by src/android/mods/birds-eye-camera. */
private object BirdsEyeCameraNative {
    init {
        NativeLibrary.load()
    }

    external fun setCameraHeight(id: Int)
}
