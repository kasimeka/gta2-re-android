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
 * Dreamcast-inspired multi-touch virtual gamepad overlay for GTA2:
 * - Left: 2D stick for optional Modern 8-Way on-foot walking (auto-synthesizes Left/Right/Up,
 *   falls back to Left/Right steering in cars), or horizontal steer slider when disabled.
 * - Right: dedicated GO (Forward/Accelerate) and REV (Back/Brake) buttons plus
 *   FIRE, JUMP/Handbrake, CAR (Enter/Exit & Confirm), HORN, W-/W+, ESC, and OPT.
 */
class TouchControlsOverlay(
    context: Context,
    private val onKey: (dik: Int, vk: Int, down: Boolean, ch: Int) -> Unit,
    private val onModernStick: (dx: Float, dy: Float, active: Boolean) -> Unit,
    private val onOpenSettings: () -> Unit
) : View(context) {

    var overlayAlpha: Float = 0.65f
        set(value) {
            field = value.coerceIn(0.15f, 1.0f)
            invalidate()
        }

    var controlsScale: Float = 0.72f
        set(value) {
            field = value.coerceIn(0.40f, 1.30f)
            if (width > 0 && height > 0) {
                layoutControls(width, height)
            }
            invalidate()
        }

    var modern8WayWalk: Boolean = true
        set(value) {
            if (field != value) {
                field = value
                stickPointerId = -1
                knobX = stickCx
                knobY = stickCy
                setSteer(false, false)
                onModernStick(0f, 0f, false)
                invalidate()
            }
        }

    private data class ActionButton(
        val id: String,
        val label: String,
        val dik: Int,
        val vk: Int,
        val ch: Int = 0,
        val isSettings: Boolean = false,
        val tintR: Int = 20,
        val tintG: Int = 20,
        val tintB: Int = 28,
        var cx: Float = 0f,
        var cy: Float = 0f,
        var r: Float = 0f,
        var pressed: Boolean = false
    )

    private val buttons = listOf(
        // Dreamcast-inspired primary right-hand buttons: dedicated Forward (A) & Reverse (Y)
        ActionButton("go", "GO", InputMapper.DIK_UP, 0x26, tintR = 20, tintG = 90, tintB = 40),
        ActionButton("rev", "REV", InputMapper.DIK_DOWN, 0x28, tintR = 110, tintG = 28, tintB = 28),
        ActionButton("fire", "FIRE", InputMapper.DIK_LCONTROL, 0x11, tintR = 130, tintG = 65, tintB = 18),
        ActionButton("jump", "JUMP", InputMapper.DIK_SPACE, 0x20, 32),
        ActionButton("car", "CAR", InputMapper.DIK_RETURN, 0x0D, 13, tintR = 25, tintG = 65, tintB = 115),
        ActionButton("horn", "HORN", InputMapper.DIK_TAB, 0x09, 9),
        ActionButton("wprev", "W-", InputMapper.DIK_Z, 0x5A, 'z'.code),
        ActionButton("wnext", "W+", InputMapper.DIK_X, 0x58, 'x'.code),
        ActionButton("esc", "ESC", InputMapper.DIK_ESCAPE, 0x1B, 27),
        ActionButton("cfg", "OPT", 0, 0, 0, isSettings = true)
    )

    // Left stick geometry (supports both 2D modern stick and horizontal steer slider)
    private var stickCx = 0f
    private var stickCy = 0f
    private var stickRadius = 0f
    private var stickHalfW = 0f
    private var stickHalfH = 0f
    private var knobX = 0f
    private var knobY = 0f
    private var stickPointerId = -1
    private val trackRect = RectF()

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
        layoutControls(w, h)
    }

    private fun layoutControls(w: Int, h: Int) {
        val unit = (min(w, h) / 10f) * controlsScale

        stickRadius = unit * 1.85f
        stickHalfW = unit * 2.15f
        stickHalfH = unit * 1.05f
        stickCx = unit * 2.55f
        stickCy = h - unit * 2.35f
        knobX = stickCx
        knobY = stickCy
        trackRect.set(
            stickCx - stickHalfW,
            stickCy - stickHalfH,
            stickCx + stickHalfW,
            stickCy + stickHalfH
        )

        val rBig = unit * 0.96f
        val rMed = unit * 0.82f
        val rSmall = unit * 0.64f
        val rx = w - unit * 1.45f
        val by = h - unit * 1.45f

        fun setBtn(id: String, cx: Float, cy: Float, r: Float) {
            buttons.first { it.id == id }.apply {
                this.cx = cx
                this.cy = cy
                this.r = r
            }
        }

        // Primary Dreamcast-style right cluster: GO (Gas/Walk) + REV (Brake/Back)
        setBtn("go", rx, by, rBig)
        setBtn("rev", rx - unit * 2.15f, by + unit * 0.2f, rMed)
        setBtn("fire", rx - unit * 1.55f, by - unit * 1.75f, rMed)
        setBtn("jump", rx + unit * 0.15f, by - unit * 2.15f, rMed * 0.92f)
        setBtn("car", rx - unit * 3.45f, by - unit * 1.35f, rMed * 0.92f)
        setBtn("horn", rx - unit * 4.05f, by + unit * 0.25f, rSmall)
        setBtn("wprev", rx - unit * 3.1f, by - unit * 3.05f, rSmall)
        setBtn("wnext", rx - unit * 1.55f, by - unit * 3.35f, rSmall)
        setBtn("esc", unit * 1.15f, unit * 0.9f, rSmall * 0.9f)
        setBtn("cfg", w - unit * 1.15f, unit * 0.9f, rSmall * 0.9f)

        textPaint.textSize = unit * 0.40f
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val a = (overlayAlpha * 255).toInt()

        fillPaint.color = Color.argb((a * 0.35f).toInt(), 20, 20, 28)
        strokePaint.color = Color.argb(a, 220, 220, 240)

        if (modern8WayWalk) {
            canvas.drawCircle(stickCx, stickCy, stickRadius, fillPaint)
            canvas.drawCircle(stickCx, stickCy, stickRadius, strokePaint)

            fillPaint.color = Color.argb((a * 0.85f).toInt(), 255, 196, 40)
            canvas.drawCircle(knobX, knobY, stickRadius * 0.40f, fillPaint)
        } else {
            canvas.drawRoundRect(trackRect, stickHalfH, stickHalfH, fillPaint)
            canvas.drawRoundRect(trackRect, stickHalfH, stickHalfH, strokePaint)

            textPaint.alpha = (a * 0.75f).toInt()
            val arrowY = stickCy - (textPaint.descent() + textPaint.ascent()) / 2f
            canvas.drawText("<", stickCx - stickHalfW + stickHalfH * 0.65f, arrowY, textPaint)
            canvas.drawText(">", stickCx + stickHalfW - stickHalfH * 0.65f, arrowY, textPaint)

            fillPaint.color = Color.argb((a * 0.85f).toInt(), 255, 196, 40)
            canvas.drawCircle(knobX, stickCy, stickHalfH * 0.72f, fillPaint)
        }

        // Action buttons
        for (b in buttons) {
            fillPaint.color = if (b.pressed) {
                Color.argb(a, 255, 180, 30)
            } else {
                Color.argb((a * 0.55f).toInt(), b.tintR, b.tintG, b.tintB)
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
                    setSteer(false, false)
                    onModernStick(0f, 0f, false)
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
        if (modern8WayWalk) {
            val dx = x - stickCx
            val dy = y - stickCy
            val dist = hypot(dx, dy)
            val clamped = min(dist, stickRadius)
            if (dist > 1e-3f) {
                knobX = stickCx + dx / dist * clamped
                knobY = stickCy + dy / dist * clamped
                onModernStick((knobX - stickCx) / stickRadius, (knobY - stickCy) / stickRadius, true)
            } else {
                knobX = stickCx
                knobY = stickCy
                onModernStick(0f, 0f, false)
            }
        } else {
            val maxOffset = stickHalfW - stickHalfH * 0.72f
            val dx = (x - stickCx).coerceIn(-maxOffset, maxOffset)
            knobX = stickCx + dx
            knobY = stickCy

            val dead = maxOffset * 0.20f
            setSteer(left = dx < -dead, right = dx > dead)
        }
    }

    private fun setSteer(left: Boolean, right: Boolean) {
        if (left != dirLeft) {
            dirLeft = left
            onKey(InputMapper.DIK_LEFT, 0x25, left, 0)
        }
        if (right != dirRight) {
            dirRight = right
            onKey(InputMapper.DIK_RIGHT, 0x27, right, 0)
        }
    }
}
