package com.gta2.android.port.controls

import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import kotlin.math.abs

/** Physical keyboard and gamepad input: mapped keys, plus the left stick or d-pad hat as direction keys. */
class GamepadInput {
    private var held = Direction.NONE

    fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        val key = InputMapper.mapAndroidKey(keyCode) ?: return false
        if (event.repeatCount == 0) {
            ControlsNative.keyDown(key)
        }
        return true
    }

    fun onKeyUp(keyCode: Int): Boolean {
        val key = InputMapper.mapAndroidKey(keyCode) ?: return false
        ControlsNative.keyUp(key)
        return true
    }

    fun onMotion(event: MotionEvent): Boolean {
        val isStickMove =
            (event.source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK &&
                event.action == MotionEvent.ACTION_MOVE
        if (!isStickMove) return false
        val next =
            padDirection(
                event.getAxisValue(MotionEvent.AXIS_HAT_X),
                event.getAxisValue(MotionEvent.AXIS_HAT_Y),
                event.getAxisValue(MotionEvent.AXIS_X),
                event.getAxisValue(MotionEvent.AXIS_Y),
            )
        ControlsNative.changeDirection(held, next)
        held = next
        return true
    }
}

/** The direction keys a pad holds: the d-pad hat ([hx], [hy]) where it is pushed, else the left stick ([ax], [ay]). */
internal fun padDirection(hx: Float, hy: Float, ax: Float, ay: Float): Direction {
    val x = if (abs(hx) > HAT_PUSHED) hx else ax
    val y = if (abs(hy) > HAT_PUSHED) hy else ay
    val steer =
        when {
            x < -PAD_DEADZONE -> Steer.LEFT
            x > PAD_DEADZONE -> Steer.RIGHT
            else -> Steer.NONE
        }
    val throttle =
        when {
            y < -PAD_DEADZONE -> Throttle.UP
            y > PAD_DEADZONE -> Throttle.DOWN
            else -> Throttle.NONE
        }
    return Direction(steer, throttle)
}

private const val HAT_PUSHED = 0.5f
private const val PAD_DEADZONE = 0.35f
