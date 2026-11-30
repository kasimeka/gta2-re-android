package com.gta2.android.controls

import com.gta2.android.common.NativeLibrary

/** Key and stick input; bound by port/controls/controls_jni.cpp, which also reports control-mode changes. */
internal object ControlsNative {
    init {
        NativeLibrary.load()
    }

    /** A key press or release (DIK scan code, VK code, typed character or 0), queued for the game. UI thread only. */
    external fun setKey(scancode: Int, vk: Int, down: Boolean, ch: Int)

    fun keyDown(key: GameKey) = setKey(key.dik, key.vk, true, key.ch)

    fun keyUp(key: GameKey) = setKey(key.dik, key.vk, false, key.ch)

    /** Releases the direction keys [from] holds that [to] doesn't, then presses the ones it adds. UI thread only. */
    fun changeDirection(from: Direction, to: Direction) {
        if (from.throttle != to.throttle) {
            from.throttle.key?.let(::keyUp)
            to.throttle.key?.let(::keyDown)
        }
        if (from.steer != to.steer) {
            from.steer.key?.let(::keyUp)
            to.steer.key?.let(::keyDown)
        }
    }

    /** Releases every key and the stick, dropping queued input. Game thread (post it with GameThread.post). */
    external fun releaseAllKeys()

    /** The stick's position, each axis -1..1, or let go, queued for the game. UI thread only. */
    external fun setStick(dx: Float, dy: Float, active: Boolean)

    /** The controls' look with every button released (premultiplied RGBA over the surface). GL thread. */
    external fun setControlsLayer(pixels: java.nio.ByteBuffer, width: Int, height: Int)

    /**
     * The look with every button pressed, over the rectangle ([left], [top], [width], [height]) holding the buttons,
     * and each button's box ([boxes]: left, top, right, bottom per button, [count] buttons); button i shows pressed
     * while bit i of [pressedMask] is set. GL thread, right after [setControlsLayer].
     */
    external fun setControlsPressedLayer(
        pixels: java.nio.ByteBuffer,
        left: Int,
        top: Int,
        width: Int,
        height: Int,
        boxes: FloatArray,
        count: Int,
        pressedMask: Int
    )

    /** No buttons are shown. GL thread. */
    external fun clearControlsPressedLayer()

    /** Which buttons are held: bit i for box i of the pressed layer. Any thread. */
    external fun setControlsPressed(mask: Int)

    /** The stick's knob: a disc of radius [r] at ([cx], [cy]) in surface pixels, ARGB colour. Any thread. */
    external fun setControlsKnob(cx: Float, cy: Float, r: Float, argb: Int)

    /** No knob (menus, controls hidden). Any thread. */
    external fun hideControlsKnob()

    @Volatile
    var controlModeListener: ((ControlMode) -> Unit)? = null

    @JvmStatic
    fun onControlModeChanged(mode: Int) {
        val parsed = ControlMode.fromId(mode) ?: error("unknown control mode id $mode from native")
        controlModeListener?.invoke(parsed)
    }
}
