package com.gta2.android.birdseyecamera

/** Built instead of the bird's-eye camera slice when it is compiled out (`-Pgta2.birdsEyeCamera=false`): the camera always rises. */
internal object BirdsEyeCameraNative {
    fun setCameraHeight(height: CameraHeight) = Unit
}
