package com.gta2.android

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.view.MotionEvent
import android.view.View
import kotlin.math.hypot
import kotlin.math.min

/**
 * Multi-touch virtual gamepad overlay for GTA2:
 * - Left: responsive virtual thumbstick (drives Up/Down/Left/Right)
 * - Right: Fire, Enter/Car, Jump/Brake, Prev/Next Weapon, Horn, Pause/Menu
 */
class TouchControlsOverlay(
    context: Context,
    private val onKey: (dik: Int, vk: Int, down: Boolean, ch: Int) -> Unit,
    private val onOpenSettings: () -> Unit
) : View(context) {

    var overlayAlpha: Float = 0.65f
        set(value) {
            field = value.coerceIn(0.15f, 1.0f)
            invalidate()
        }

    private data class ActionButton(
        val id: String,
        val label: String,
        val dik: Int,
        val vk: Int,
        val ch: Int = 0,
        val isSettings: Boolean = false,
        var cx: Float = 0f,
        var cy: Float = 0f,
        var r: Float = 0f,
        var pressed: Boolean = false
    )

    private val buttons = listOf(
        ActionButton("fire", "FIRE", InputMapper.DIK_LCONTROL, 0x11),
        ActionButton("car", "CAR", InputMapper.DIK_RETURN, 0x0D, 13),
        ActionButton("jump", "JUMP", InputMapper.DIK_SPACE, 0x20, 32),
        ActionButton("horn", "HORN", InputMapper.DIK_TAB, 0x09, 9),
        ActionButton("wprev", "W-", InputMapper.DIK_Z, 0x5A, 'z'.code),
        ActionButton("wnext", "W+", InputMapper.DIK_X, 0x58, 'x'.code),
        ActionButton("esc", "ESC", InputMapper.DIK_ESCAPE, 0x1B, 27),
        ActionButton("cfg", "OPT", 0, 0, 0, isSettings = true)
    )

    private var stickCx = 0f
    private var stickCy = 0f
    private var stickRadius = 0f
    private var knobX = 0f
    private var knobY = 0f
    private var stickPointerId = -1

    private var dirUp = false
    private var dirDown = false
    private var dirLeft = false
    private var dirRight = false

    private val buttonPointers = mutableMapOf<Int, ActionButton>()

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val strokePaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 3f
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        textAlign = Paint.Align.CENTER
        color = Color.WHITE
        isFakeBoldText = true
    }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        val unit = min(w, h) / 10f
        stickRadius = unit * 1.85f
        stickCx = unit * 2.4f
        stickCy = h - unit * 2.5f
        knobX = stickCx
        knobY = stickCy

        val rBig = unit * 0.92f
        val rSmall = unit * 0.68f
        val rx = w - unit * 1.7f
        val by = h - unit * 1.6f

        fun setBtn(id: String, cx: Float, cy: Float, r: Float) {
            buttons.first { it.id == id }.apply {
                this.cx = cx
                this.cy = cy
                this.r = r
            }
        }

        setBtn("fire", rx, by - unit * 0.3f, rBig)
        setBtn("jump", rx - unit * 2.1f, by + unit * 0.2f, rBig * 0.88f)
        setBtn("car", rx - unit * 1.8f, by - unit * 1.9f, rBig * 0.88f)
        setBtn("horn", rx + unit * 0.1f, by - unit * 2.5f, rSmall)
        setBtn("wprev", rx - unit * 3.6f, by - unit * 0.5f, rSmall)
        setBtn("wnext", rx - unit * 3.6f, by - unit * 2.1f, rSmall)
        setBtn("esc", unit * 1.2f, unit * 0.95f, rSmall * 0.9f)
        setBtn("cfg", w - unit * 1.2f, unit * 0.95f, rSmall * 0.9f)

        textPaint.textSize = unit * 0.42f
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val a = (overlayAlpha * 255).toInt()

        // Stick base
        fillPaint.color = Color.argb((a * 0.35f).toInt(), 20, 20, 28)
        strokePaint.color = Color.argb(a, 220, 220, 240)
        canvas.drawCircle(stickCx, stickCy, stickRadius, fillPaint)
        canvas.drawCircle(stickCx, stickCy, stickRadius, strokePaint)

        // Stick knob
        fillPaint.color = Color.argb((a * 0.85f).toInt(), 255, 196, 40)
        canvas.drawCircle(knobX, knobY, stickRadius * 0.42f, fillPaint)

        // Action buttons
        for (b in buttons) {
            fillPaint.color = if (b.pressed) {
                Color.argb(a, 255, 180, 30)
            } else {
                Color.argb((a * 0.45f).toInt(), 20, 20, 28)
            }
            strokePaint.color = Color.argb(a, 235, 235, 245)
            canvas.drawCircle(b.cx, b.cy, b.r, fillPaint)
            canvas.drawCircle(b.cx, b.cy, b.r, strokePaint)

            textPaint.alpha = a
            val ty = b.cy - (textPaint.descent() + textPaint.ascent()) / 2f
            canvas.drawText(b.label, b.cx, ty, textPaint)
        }
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val action = event.actionMasked
        val idx = event.actionIndex
        val pid = event.getPointerId(idx)

        when (action) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val x = event.getX(idx)
                val y = event.getY(idx)
                val hitBtn = buttons.firstOrNull { hypot(x - it.cx, y - it.cy) <= it.r * 1.25f }
                if (hitBtn != null) {
                    if (hitBtn.isSettings) {
                        onOpenSettings()
                    } else {
                        hitBtn.pressed = true
                        buttonPointers[pid] = hitBtn
                        onKey(hitBtn.dik, hitBtn.vk, true, hitBtn.ch)
                    }
                    invalidate()
                    return true
                }
                if (stickPointerId == -1 && x < width * 0.45f && y > height * 0.25f) {
                    stickPointerId = pid
                    updateStick(x, y)
                    invalidate()
                    return true
                }
            }

            MotionEvent.ACTION_MOVE -> {
                if (stickPointerId != -1) {
                    val pIdx = event.findPointerIndex(stickPointerId)
                    if (pIdx >= 0) {
                        updateStick(event.getX(pIdx), event.getY(pIdx))
                        invalidate()
                    }
                }
            }

            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                if (pid == stickPointerId || action == MotionEvent.ACTION_CANCEL) {
                    stickPointerId = -1
                    knobX = stickCx
                    knobY = stickCy
                    setDirections(false, false, false, false)
                    invalidate()
                }
                val btn = buttonPointers.remove(pid)
                if (btn != null) {
                    btn.pressed = false
                    onKey(btn.dik, btn.vk, false, btn.ch)
                    invalidate()
                }
                if (action == MotionEvent.ACTION_CANCEL) {
                    for ((_, b) in buttonPointers) {
                        b.pressed = false
                        onKey(b.dik, b.vk, false, b.ch)
                    }
                    buttonPointers.clear()
                    invalidate()
                }
            }
        }
        return true
    }

    private fun updateStick(x: Float, y: Float) {
        val dx = x - stickCx
        val dy = y - stickCy
        val dist = hypot(dx, dy)
        val clamped = min(dist, stickRadius)
        if (dist > 1e-3f) {
            knobX = stickCx + dx / dist * clamped
            knobY = stickCy + dy / dist * clamped
        } else {
            knobX = stickCx
            knobY = stickCy
        }

        val dead = stickRadius * 0.24f
        setDirections(
            up = dy < -dead,
            down = dy > dead,
            left = dx < -dead,
            right = dx > dead
        )
    }

    private fun setDirections(up: Boolean, down: Boolean, left: Boolean, right: Boolean) {
        if (up != dirUp) { dirUp = up; onKey(InputMapper.DIK_UP, 0x26, up, 0) }
        if (down != dirDown) { dirDown = down; onKey(InputMapper.DIK_DOWN, 0x28, down, 0) }
        if (left != dirLeft) { dirLeft = left; onKey(InputMapper.DIK_LEFT, 0x25, left, 0) }
        if (right != dirRight) { dirRight = right; onKey(InputMapper.DIK_RIGHT, 0x27, right, 0) }
    }
}
