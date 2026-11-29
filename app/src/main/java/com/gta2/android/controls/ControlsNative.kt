package com.gta2.android.controls

import com.gta2.android.common.NativeLibrary

/** Key and stick input; bound by port/controls/controls_jni.cpp, which also reports control-mode changes. */
internal object ControlsNative {
    init {
        NativeLibrary.load()
    }

    external fun setKey(scancode: Int, vk: Int, down: Boolean, ch: Int)
    external fun releaseAllKeys()
    external fun setStick(dx: Float, dy: Float, active: Boolean)

    @Volatile
    var controlModeListener: ((ControlMode) -> Unit)? = null

    @JvmStatic
    fun onControlModeChanged(mode: Int) {
        controlModeListener?.invoke(ControlMode.fromId(mode) ?: ControlMode.MENU)
    }
}
