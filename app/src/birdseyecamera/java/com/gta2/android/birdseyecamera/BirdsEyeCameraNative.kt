package com.gta2.android.birdseyecamera

import com.gta2.android.common.NativeLibrary

/** The camera height; bound by port/birdseyecamera. Call it on the game's thread, which reads it while updating the camera. */
internal object BirdsEyeCameraNative {
    init {
        NativeLibrary.load()
    }

    fun setCameraHeight(height: CameraHeight) = setCameraHeight(height.id)

    private external fun setCameraHeight(id: Int)
}
