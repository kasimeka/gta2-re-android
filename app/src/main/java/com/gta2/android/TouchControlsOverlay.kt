package com.gta2.android

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.util.AttributeSet
import android.view.MotionEvent
import android.view.View
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min

/**
 * Context-aware multi-touch virtual gamepad overlay for GTA2:
 * - MODE_MENU (0): Clean D-Pad + OK / BACK + OPT
 * - MODE_ON_FOOT (1): 2D 8-way stick (or horizontal steer + GO/REV when disabled) + FIRE/JUMP/CAR/HORN/W-/W+
 * - MODE_IN_CAR (2): Horizontal Dreamcast steer slider + GAS/BRK/HBRK/EXIT/FIRE/HORN/W-/W+
 */
class TouchControlsOverlay(
    context: Context,
    private val onKey: (dik: Int, vk: Int, down: Boolean, ch: Int) -> Unit,
    private val onModernStick: (dx: Float, dy: Float, active: Boolean) -> Unit,
    private val onOpenSettings: () -> Unit
) : View(context) {

    @JvmOverloads
    constructor(context: Context, attrs: AttributeSet? = null, defStyleAttr: Int = 0) : this(
        context,
        { _, _, _, _ -> },
        { _, _, _ -> },
        {}
    )


    var overlayAlpha: Float = 0.30f
        set(value) {
            field = value.coerceIn(0.15f, 1.0f)
            invalidate()
        }

    var controlsScale: Float = 0.75f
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
                releaseStick()
                invalidate()
            }
        }

    var controlMode: ControlMode = ControlMode.MENU
        set(value) {
            if (field != value) {
                val prev = field
                field = value
                if (prev == ControlMode.MENU || value == ControlMode.MENU) {
                    releaseAll()
                } else if (stickPointerId != -1) {
                    if (value == ControlMode.IN_CAR) {
                        onModernStick(0f, 0f, false)
                    }
                    updateStick(lastStickTouchX, lastStickTouchY)
                }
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

    private val menuButtons = listOf(
        ActionButton("m_up", "^", InputMapper.DIK_UP, 0x26),
        ActionButton("m_down", "v", InputMapper.DIK_DOWN, 0x28),
        ActionButton("m_left", "<", InputMapper.DIK_LEFT, 0x25),
        ActionButton("m_right", ">", InputMapper.DIK_RIGHT, 0x27),
        ActionButton("m_ok", "OK", InputMapper.DIK_RETURN, 0x0D, 13, tintR = 20, tintG = 90, tintB = 40),
        ActionButton("m_back", "BACK", InputMapper.DIK_ESCAPE, 0x1B, 27, tintR = 110, tintG = 28, tintB = 28),
        ActionButton("m_cfg", "OPT", 0, 0, 0, isSettings = true)
    )

    private val gameButtons = listOf(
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

    // Left stick geometry
    private var stickCx = 0f
    private var stickCy = 0f
    private var stickRadius = 0f
    private var stickHalfW = 0f
    private var stickHalfH = 0f
    private var knobX = 0f
    private var knobY = 0f
    private var stickPointerId = -1
    private var lastStickTouchX = 0f
    private var lastStickTouchY = 0f
    private val trackRect = RectF()

    var portraitCompactLayout: Boolean = false
        set(value) {
            if (field != value) {
                field = value
                if (width > 0 && height > 0) layoutControls(width, height)
                invalidate()
            }
        }

    private var dirLeft = false
    private var dirRight = false
    private var dirUp = false
    private var dirDown = false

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

    var dualScreenEnabled: Boolean = false
        set(value) {
            if (field != value) {
                field = value
                invalidate()
            }
        }

    var portraitScheme: ControlScheme = ControlScheme.CLASSIC
        set(value) {
            if (field != value) {
                field = value
                if (width > 0 && height > 0) layoutControls(width, height)
                invalidate()
            }
        }

    var landscapeScheme: ControlScheme = ControlScheme.CLASSIC
        set(value) {
            if (field != value) {
                field = value
                if (width > 0 && height > 0) layoutControls(width, height)
                invalidate()
            }
        }

    private var pushedPanels: DualScreenPanels? = null

    // Lowest HUD pixel left/right of the quadrant split, measured by the renderer; -1 = unknown.
    private var hudContentLeft = -1f
    private var hudContentRight = -1f

    fun setHudContentBottoms(left: Float, right: Float) {
        hudContentLeft = left
        hudContentRight = right
        invalidate()
    }

    private fun isPortraitCompact(): Boolean =
        if (height > width) portraitScheme == ControlScheme.COMPACT else landscapeScheme == ControlScheme.COMPACT

    private fun use2DStick(): Boolean =
        (controlMode == ControlMode.ON_FOOT && modern8WayWalk) ||
            (controlMode == ControlMode.IN_CAR && isPortraitCompact())

    private fun activeButtons(): List<ActionButton> {
        if (controlMode == ControlMode.MENU) return menuButtons
        if (isPortraitCompact()) {
            return gameButtons.filter { it.id != "go" && it.id != "rev" }
        }
        if (controlMode == ControlMode.ON_FOOT && modern8WayWalk) {
            // In 8-way walk mode, left stick handles forward/turning; keep REV to back up
            return gameButtons.filter { it.id != "go" }
        }
        return gameButtons
    }

    private val inCarLabels = mapOf(
        "go" to "GAS",
        "jump" to "HBRK",
        "car" to "EXIT"
    )

    private fun displayLabel(b: ActionButton): String =
        if (controlMode == ControlMode.IN_CAR) inCarLabels[b.id] ?: b.label else b.label

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        layoutControls(w, h)
    }

    private fun layoutControls(w: Int, h: Int) {
        val unit = (min(w, h) / 10f) * controlsScale

        // Left stick (shifted up and inward from bottom-left corner)
        stickRadius = unit * 1.85f
        stickHalfW = unit * 2.15f
        stickHalfH = unit * 1.05f
        stickCx = unit * 3.15f
        stickCy = h - unit * 2.85f
        if (stickPointerId == -1) {
            knobX = stickCx
            knobY = stickCy
        }
        trackRect.set(
            stickCx - stickHalfW,
            stickCy - stickHalfH,
            stickCx + stickHalfW,
            stickCy + stickHalfH
        )

        val rBig = unit * 0.96f
        val rMed = unit * 0.82f
        val rSmall = unit * 0.64f
        val rx = w - unit * 2.05f
        val by = h - unit * 2.05f

        fun setGameBtn(id: String, cx: Float, cy: Float, r: Float) {
            gameButtons.first { it.id == id }.apply {
                this.cx = cx; this.cy = cy; this.r = r
            }
        }
        fun setMenuBtn(id: String, cx: Float, cy: Float, r: Float) {
            menuButtons.first { it.id == id }.apply {
                this.cx = cx; this.cy = cy; this.r = r
            }
        }

        // Gameplay buttons
        setGameBtn("go", rx, by, rBig)
        setGameBtn("rev", rx - unit * 2.15f, by + unit * 0.2f, rMed)
        setGameBtn("fire", rx - unit * 1.55f, by - unit * 1.75f, rMed)
        val jumpX = rx + unit * 0.15f
        val jumpY = by - unit * 2.15f
        setGameBtn("jump", jumpX, jumpY, rMed * 0.92f)
        setGameBtn("car", rx - unit * 3.45f, by - unit * 1.35f, rMed * 0.92f)
        setGameBtn("horn", rx - unit * 4.05f, by + unit * 0.25f, rSmall)
        setGameBtn("wprev", rx - unit * 3.1f, by - unit * 3.05f, rSmall)
        setGameBtn("wnext", rx - unit * 1.55f, by - unit * 3.35f, rSmall)
        val isPortrait = h > w
        val bottomY = h - unit * 1.15f
        if (isPortraitCompact()) {
            // 2D thumb stick centered in bottom panel (0.77..1.00)
            stickRadius = unit * 1.95f
            stickCx = w * 0.30f
            stickCy = h * 0.885f
            if (stickPointerId == -1) {
                knobX = stickCx
                knobY = stickCy
            }

            // Tight arc of 3 big action buttons cleanly inside bottom panel
            setGameBtn("fire", w * 0.77f, h * 0.92f, rBig * 1.05f)
            setGameBtn("car", w * 0.63f, h * 0.84f, rMed * 0.96f)
            setGameBtn("jump", w * 0.85f, h * 0.835f, rMed * 0.96f)

            // Utility strip sits directly on top of the thumb controls' panel
            val thumbsTop = minOf(stickCy - stickRadius, gameButtons.filter { it.id in COMPACT_THUMB_IDS }.minOf { it.cy - it.r })
            val rStrip = rSmall * 0.78f
            val stripY = thumbsTop - unit * PANEL_PAD_UNITS * 2f - rStrip
            setGameBtn("esc", w * 0.14f, stripY, rStrip)
            setGameBtn("cfg", w * 0.32f, stripY, rStrip)
            setGameBtn("horn", w * 0.50f, stripY, rStrip)
            setGameBtn("wprev", w * 0.68f, stripY, rStrip)
            setGameBtn("wnext", w * 0.86f, stripY, rStrip)
        } else if (isPortrait) {
            // In portrait, stack OPT and ESC on the right above JUMP with comfortable spacing
            setGameBtn("cfg", jumpX, jumpY - unit * 1.95f, rSmall * 0.88f)
            setGameBtn("esc", jumpX, jumpY - unit * 3.55f, rSmall * 0.88f)
        } else {
            // Place ESC and OPT side-by-side at bottom-center, clear of city names and corner HUDs
            setGameBtn("esc", w * 0.5f - unit * 0.8f, bottomY, rSmall * 0.88f)
            setGameBtn("cfg", w * 0.5f + unit * 0.8f, bottomY, rSmall * 0.88f)
        }

        // Menu D-pad + OK/BACK
        val dCx = unit * 3.1f
        val dCy = h - unit * 2.85f
        val dStep = unit * 1.35f
        setMenuBtn("m_up", dCx, dCy - dStep, rMed * 0.92f)
        setMenuBtn("m_down", dCx, dCy + dStep, rMed * 0.92f)
        setMenuBtn("m_left", dCx - dStep, dCy, rMed * 0.92f)
        setMenuBtn("m_right", dCx + dStep, dCy, rMed * 0.92f)
        setMenuBtn("m_ok", rx, by - unit * 0.4f, rBig)
        setMenuBtn("m_back", rx - unit * 2.1f, by + unit * 0.1f, rMed)
        if (isPortrait) {
            setMenuBtn("m_cfg", jumpX, jumpY - unit * 1.95f, rSmall * 0.88f)
        } else {
            setMenuBtn("m_cfg", w * 0.5f + unit * 0.8f, bottomY, rSmall * 0.88f)
        }

        textPaint.textSize = unit * 0.40f
    }

    // Panel colours are toned toward grey and darkened so they sit quietly next to the game at night.
    private fun muted(r: Int, g: Int, b: Int): Int {
        val luma = 0.299f * r + 0.587f * g + 0.114f * b
        fun channel(c: Int) = ((luma + (c - luma) * PANEL_SATURATION) * PANEL_BRIGHTNESS).toInt().coerceIn(0, 255)
        return Color.argb(255, channel(r), channel(g), channel(b))
    }

    private fun drawGta2Panel(canvas: Canvas, box: Box, fillColor: Int, hiColor: Int, loColor: Int) {
        val b = (3f * resources.displayMetrics.density).coerceAtLeast(2f)
        fillPaint.color = fillColor
        canvas.drawRect(box.left, box.top, box.right, box.bottom, fillPaint)

        // GTA2 PC-style 3D metallic bevel (top/left highlight, bottom/right shadow)
        fillPaint.color = hiColor
        canvas.drawRect(box.left, box.top, box.right, box.top + b, fillPaint)
        canvas.drawRect(box.left, box.top, box.left + b, box.bottom, fillPaint)

        fillPaint.color = loColor
        canvas.drawRect(box.left, box.bottom - b, box.right, box.bottom, fillPaint)
        canvas.drawRect(box.right - b, box.top, box.right, box.bottom, fillPaint)

        strokePaint.color = Color.argb(230, 8, 10, 14)
        strokePaint.strokeWidth = 2f
        canvas.drawRect(box.left + 1f, box.top + 1f, box.right - 1f, box.bottom - 1f, strokePaint)
        strokePaint.strokeWidth = 3f
    }

    private fun buttonBox(b: ActionButton) = Box.circle(b.cx, b.cy, b.r)

    // Panels wrap the controls they hold, so they follow the touch-controls scale.
    private fun dualScreenPanels(w: Float, h: Float): DualScreenPanels {
        val unit = (min(w, h) / 10f) * controlsScale
        val pad = unit * PANEL_PAD_UNITS
        val stick = Box.circle(stickCx, stickCy, stickRadius)
        val hud = HudContent(hudContentLeft, hudContentRight)
        if (isPortraitCompact()) {
            val stripButtons = gameButtons.filter { it.id in COMPACT_STRIP_IDS }
            val strip = stripButtons.map(::buttonBox).reduce(Box::union)
            val thumbs = gameButtons.filter { it.id in COMPACT_THUMB_IDS }.map(::buttonBox).fold(stick, Box::union)
            val panels = DualScreenLayout.compact(w, h, pad, strip.bottom - strip.top, thumbs, hud)
            // The strip sheet may grow; keep its buttons centred in it.
            val stripPanel = panels.controls.first { it.style == PanelStyle.STRIP }.box
            val stripCy = (stripPanel.top + stripPanel.bottom) / 2f
            for (b in stripButtons) b.cy = stripCy
            return panels
        }
        // Union of the 2D stick and the steering slider, so the panel doesn't jump between on foot and in car.
        val stickArea = stick.union(Box(trackRect.left, trackRect.top, trackRect.right, trackRect.bottom))
        val buttons = gameButtons.map(::buttonBox).reduce(Box::union)
        return DualScreenLayout.classic(w, h, pad, stickArea, buttons, hud)
    }

    private fun pushPanels(panels: DualScreenPanels) {
        if (panels.hudLeft == pushedPanels?.hudLeft && panels.hudRight == pushedPanels?.hudRight) return
        pushedPanels = panels
        val l = panels.hudLeft
        val r = panels.hudRight
        NativeEngine.nativeSetDualScreenPanels(l.left, l.top, l.right, l.bottom, r.left, r.top, r.right, r.bottom)
    }

    private fun drawDualScreenPanels(canvas: Canvas, panels: DualScreenPanels) {
        // HUD quadrant fills are cleared in GL behind the HUD; only their bevels are drawn here.
        drawGta2Panel(canvas, panels.hudLeft, Color.TRANSPARENT, muted(255, 120, 110), muted(40, 6, 10))
        drawGta2Panel(canvas, panels.hudRight, Color.TRANSPARENT, muted(110, 160, 255), muted(6, 14, 40))
        for (panel in panels.controls) {
            when (panel.style) {
                PanelStyle.STICK -> drawGta2Panel(canvas, panel.box, muted(22, 74, 90), muted(95, 190, 210), muted(6, 26, 34))
                PanelStyle.BUTTONS -> drawGta2Panel(canvas, panel.box, muted(46, 53, 69), muted(135, 148, 175), muted(18, 22, 30))
                PanelStyle.STRIP -> drawGta2Panel(canvas, panel.box, muted(34, 78, 58), muted(110, 185, 145), muted(14, 34, 24))
            }
        }
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val w = width.toFloat()
        val h = height.toFloat()
        if (dualScreenEnabled && h > w && controlMode != ControlMode.MENU) {
            val panels = dualScreenPanels(w, h)
            pushPanels(panels)
            drawDualScreenPanels(canvas, panels)
        }
        val a = (overlayAlpha * 255).toInt()

        if (controlMode != ControlMode.MENU) {
            fillPaint.color = Color.argb((a * 0.35f).toInt(), 20, 20, 28)
            strokePaint.color = Color.argb(a, 220, 220, 240)

            if (use2DStick()) {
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
        }

        for (b in activeButtons()) {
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
            canvas.drawText(displayLabel(b), b.cx, ty, textPaint)
        }
    }

    override fun performClick(): Boolean {
        super.performClick()
        return true
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (event.actionMasked == MotionEvent.ACTION_UP) {
            performClick()
        }
        val action = event.actionMasked
        val idx = event.actionIndex
        val pid = event.getPointerId(idx)

        when (action) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val x = event.getX(idx)
                val y = event.getY(idx)
                val hitBtn = activeButtons().firstOrNull { hypot(x - it.cx, y - it.cy) <= it.r * 1.25f }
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
                val stickMaxX = if (isPortraitCompact()) width * 0.56f else width * 0.45f
                val stickMinY = if (isPortraitCompact()) height * 0.72f else height * 0.25f
                if (controlMode != ControlMode.MENU && stickPointerId == -1 && x < stickMaxX && y > stickMinY) {
                    stickPointerId = pid
                    lastStickTouchX = x
                    lastStickTouchY = y
                    updateStick(x, y)
                    invalidate()
                    return true
                }
            }

            MotionEvent.ACTION_MOVE -> {
                if (stickPointerId != -1 && controlMode != ControlMode.MENU) {
                    val pIdx = event.findPointerIndex(stickPointerId)
                    if (pIdx >= 0) {
                        lastStickTouchX = event.getX(pIdx)
                        lastStickTouchY = event.getY(pIdx)
                        updateStick(lastStickTouchX, lastStickTouchY)
                        invalidate()
                    }
                }
            }

            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                if (pid == stickPointerId || action == MotionEvent.ACTION_CANCEL) {
                    releaseStick()
                    invalidate()
                }
                val btn = buttonPointers.remove(pid)
                if (btn != null) {
                    btn.pressed = false
                    onKey(btn.dik, btn.vk, false, btn.ch)
                    invalidate()
                }
                if (action == MotionEvent.ACTION_CANCEL) {
                    releaseAll()
                    invalidate()
                }
            }
        }
        return true
    }

    private fun releaseStick() {
        stickPointerId = -1
        knobX = stickCx
        knobY = stickCy
        setSteer(false, false)
        setThrottle(false, false)
        onModernStick(0f, 0f, false)
    }

    private fun setThrottle(up: Boolean, down: Boolean) {
        if (up != dirUp) {
            dirUp = up
            onKey(InputMapper.DIK_UP, 0x26, up, 0)
        }
        if (down != dirDown) {
            dirDown = down
            onKey(InputMapper.DIK_DOWN, 0x28, down, 0)
        }
    }

    fun releaseAll() {
        releaseStick()
        for ((_, b) in buttonPointers) {
            b.pressed = false
            onKey(b.dik, b.vk, false, b.ch)
        }
        buttonPointers.clear()
        invalidate()
    }

    private fun updateStick(x: Float, y: Float) {
        if (use2DStick()) {
            val dx = x - stickCx
            val dy = y - stickCy
            val dist = hypot(dx, dy)
            val clamped = min(dist, stickRadius)
            if (dist > 1e-3f) {
                knobX = stickCx + dx / dist * clamped
                knobY = stickCy + dy / dist * clamped
                val nx = (knobX - stickCx) / stickRadius
                val ny = (knobY - stickCy) / stickRadius
                if (controlMode == ControlMode.IN_CAR && isPortraitCompact()) {
                    setSteer(nx < -0.22f, nx > 0.22f)
                    setThrottle(ny < -0.22f, ny > 0.28f)
                } else {
                    setThrottle(false, false)
                    onModernStick(nx, ny, true)
                }
            } else {
                knobX = stickCx
                knobY = stickCy
                setSteer(false, false)
                setThrottle(false, false)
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

private const val PANEL_PAD_UNITS = 0.55f
private const val PANEL_SATURATION = 0.4f
private const val PANEL_BRIGHTNESS = 0.75f
private val COMPACT_STRIP_IDS = setOf("esc", "cfg", "horn", "wprev", "wnext")
private val COMPACT_THUMB_IDS = setOf("fire", "car", "jump")

/** A rectangle in view pixels. */
data class Box(val left: Float, val top: Float, val right: Float, val bottom: Float) {
    fun union(other: Box) = Box(min(left, other.left), min(top, other.top), max(right, other.right), max(bottom, other.bottom))

    companion object {
        fun circle(cx: Float, cy: Float, r: Float) = Box(cx - r, cy - r, cx + r, cy + r)
    }
}

enum class PanelStyle { STICK, BUTTONS, STRIP }

data class ControlPanel(val box: Box, val style: PanelStyle)

/** Background panels for portrait dual-screen; the HUD boxes are also sent to the native renderer. */
data class DualScreenPanels(val hudLeft: Box, val hudRight: Box, val controls: List<ControlPanel>)

/** Lowest drawn HUD pixel left and right of the quadrant split, in view pixels; negative = unknown. */
data class HudContent(val leftBottom: Float, val rightBottom: Float)

/**
 * Panels tile the band under the world view with no gaps; neighbouring bevels touch. Each column is
 * shared in proportion to what its sheets hold, so spare space spreads evenly instead of pooling in one sheet.
 */
object DualScreenLayout {
    const val VIEWPORT_FRAC = 0.50f
    private const val HUD_SPLIT = 0.42f
    private const val MIN_SPLIT = 0.30f
    private const val MAX_SPLIT = 0.60f
    private const val MIN_HUD_FRAC = 0.08f
    private const val UNKNOWN_HUD_FRAC = 0.12f

    /** Two columns: HUD quadrant over the stick panel on the left, over the buttons panel on the right. */
    fun classic(w: Float, h: Float, pad: Float, stick: Box, buttons: Box, hud: HudContent): DualScreenPanels {
        val top = h * VIEWPORT_FRAC
        val split = ((stick.right + buttons.left) / 2f).coerceIn(w * MIN_SPLIT, w * MAX_SPLIT)
        val leftBottom = hudBottomOverControls(top, h, pad, hud.leftBottom, stick)
        val rightBottom = hudBottomOverControls(top, h, pad, hud.rightBottom, buttons)
        return DualScreenPanels(
            hudLeft = Box(0f, top, split, leftBottom),
            hudRight = Box(split, top, w, rightBottom),
            controls = listOf(
                ControlPanel(Box(0f, leftBottom, split, h), PanelStyle.STICK),
                ControlPanel(Box(split, rightBottom, w, h), PanelStyle.BUTTONS)
            )
        )
    }

    /** HUD quadrants, then the utility strip, then the thumb panel, stacked down to the screen bottom. */
    fun compact(w: Float, h: Float, pad: Float, stripContent: Float, thumbs: Box, hud: HudContent): DualScreenPanels {
        val top = h * VIEWPORT_FRAC
        val hudContent = hudHeight(max(hud.leftBottom, hud.rightBottom), top, h) + pad
        val (hudH, stripH) = shareColumn(h - top, listOf(hudContent, stripContent + 2f * pad, h - (thumbs.top - pad)), h)
        val hudBottom = top + hudH
        val thumbsTop = hudBottom + stripH
        val split = w * HUD_SPLIT
        return DualScreenPanels(
            hudLeft = Box(0f, top, split, hudBottom),
            hudRight = Box(split, top, w, hudBottom),
            controls = listOf(
                ControlPanel(Box(0f, hudBottom, w, thumbsTop), PanelStyle.STRIP),
                ControlPanel(Box(0f, thumbsTop, w, h), PanelStyle.BUTTONS)
            )
        )
    }

    private fun hudBottomOverControls(top: Float, h: Float, pad: Float, hudContentBottom: Float, controls: Box): Float {
        val (hudH, _) = shareColumn(h - top, listOf(hudHeight(hudContentBottom, top, h) + pad, h - (controls.top - pad)), h)
        return top + hudH
    }

    private fun hudHeight(contentBottom: Float, top: Float, h: Float): Float =
        if (contentBottom < 0f) h * UNKNOWN_HUD_FRAC else max(contentBottom - top, h * MIN_HUD_FRAC)

    /**
     * Heights for sheets stacked top to bottom in a column of height [span]. Spare space is shared in
     * proportion to each sheet's content; if the content doesn't fit, the first (HUD) sheet gives way.
     */
    private fun shareColumn(span: Float, contents: List<Float>, h: Float): List<Float> {
        val total = contents.sum()
        if (total <= span) return contents.map { it * span / total }
        val rest = contents.drop(1).sum()
        return listOf(max(span - rest, h * MIN_HUD_FRAC)) + contents.drop(1)
    }
}
