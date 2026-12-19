package com.gta2.android.port.controls

import com.gta2.android.common.NativeLibrary

/**
 * Key and stick input; bound by src/android/port/controls/controls_jni.cpp, which also reports control-mode changes.
 */
@Suppress("TooManyFunctions") // one function per native entry point
internal object ControlsNative {
    init {
        NativeLibrary.load()
    }

    // A key press or release (DIK scan code, VK code, typed character or 0), queued for the game.
    private external fun setKey(scancode: Int, vk: Int, down: Boolean, ch: Int)

    /** UI thread only, like [keyUp]. */
    fun keyDown(key: GameKey) = setKey(key.dik, key.vk, true, key.ch)

    fun keyUp(key: GameKey) = setKey(key.dik, key.vk, false, key.ch)

    /** Presses and releases [key]. UI thread only. */
    fun tap(key: GameKey) {
        keyDown(key)
        keyUp(key)
    }

    /** Types [ch] with the key that types it in the game's keyboard layout, if any. UI thread only. */
    external fun typeChar(ch: Char)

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

    // The stick's position, each axis -1..1, or let go (inactive), queued for the game.
    private external fun setStick(dx: Float, dy: Float, active: Boolean)

    /** The stick held at ([dx], [dy]), each axis -1..1. UI thread only. */
    fun stickAt(dx: Float, dy: Float) = setStick(dx, dy, true)

    /** The stick let go. UI thread only. */
    fun stickReleased() = setStick(0f, 0f, false)

    /** The controls' look with every button released (premultiplied RGBA over the surface). GL thread. */
    external fun setControlsLayer(pixels: java.nio.ByteBuffer, width: Int, height: Int)

    /**
     * The look with every button pressed, over the rectangle ([left], [top], [width], [height]) holding the buttons,
     * and each button's box ([boxes]: left, top, right, bottom per button, [count] buttons); button i shows pressed
     * while bit i of [pressedMask] is set. GL thread, right after [setControlsLayer].
     */
    @Suppress("LongParameterList") // JNI: the region, its boxes and the mask as plain values
    external fun setControlsPressedLayer(
        pixels: java.nio.ByteBuffer,
        left: Int,
        top: Int,
        width: Int,
        height: Int,
        boxes: FloatArray,
        count: Int,
        pressedMask: Int,
    )

    /** No buttons are shown. GL thread. */
    external fun clearControlsPressedLayer()

    /** Which buttons are held: bit i for box i of the pressed layer. Any thread. */
    external fun setControlsPressed(mask: Int)

    /** The stick's knob: a disc of radius [r] at ([cx], [cy]) in surface pixels, ARGB colour. Any thread. */
    external fun setControlsKnob(cx: Float, cy: Float, r: Float, argb: Int)

    /** No knob (menus, controls hidden). Any thread. */
    external fun hideControlsKnob()

    @JvmStatic
    fun onControlModeChanged(mode: Int) {
        val parsed = ControlMode.fromId(mode) ?: error("unknown control mode id $mode from native")
        Controls.controlModeListener?.invoke(parsed)
    }
}
