package com.gta2.android.controls

import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import kotlin.math.abs

/** Physical keyboard and gamepad input: mapped keys, plus the left stick or d-pad hat as direction keys. */
class GamepadInput {
    private var padUp = false
    private var padDown = false
    private var padLeft = false
    private var padRight = false

    fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        val m = InputMapper.mapAndroidKey(keyCode) ?: return false
        if (event.repeatCount == 0) {
            ControlsNative.setKey(m.dik, m.vk, true, m.ch)
        }
        return true
    }

    fun onKeyUp(keyCode: Int): Boolean {
        val m = InputMapper.mapAndroidKey(keyCode) ?: return false
        ControlsNative.setKey(m.dik, m.vk, false, m.ch)
        return true
    }

    fun onMotion(event: MotionEvent): Boolean {
        val isStickMove = (event.source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK &&
            event.action == MotionEvent.ACTION_MOVE
        if (!isStickMove) return false
        val hx = event.getAxisValue(MotionEvent.AXIS_HAT_X)
        val hy = event.getAxisValue(MotionEvent.AXIS_HAT_Y)
        val ax = if (abs(hx) > 0.5f) hx else event.getAxisValue(MotionEvent.AXIS_X)
        val ay = if (abs(hy) > 0.5f) hy else event.getAxisValue(MotionEvent.AXIS_Y)

        padUp = sendIfChanged(padUp, ay < -DEADZONE, InputMapper.DIK_UP, 0x26)
        padDown = sendIfChanged(padDown, ay > DEADZONE, InputMapper.DIK_DOWN, 0x28)
        padLeft = sendIfChanged(padLeft, ax < -DEADZONE, InputMapper.DIK_LEFT, 0x25)
        padRight = sendIfChanged(padRight, ax > DEADZONE, InputMapper.DIK_RIGHT, 0x27)
        return true
    }

    private fun sendIfChanged(held: Boolean, want: Boolean, dik: Int, vk: Int): Boolean {
        if (held != want) ControlsNative.setKey(dik, vk, want, 0)
        return want
    }

    private companion object {
        const val DEADZONE = 0.35f
    }
}
