package com.gta2.android.controls

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.RectF
import android.view.MotionEvent
import android.view.View
import androidx.core.graphics.createBitmap
import androidx.core.graphics.withRotation
import androidx.core.graphics.withTranslation
import androidx.core.view.isVisible
import com.gta2.android.common.Box
import com.gta2.android.common.Orientation
import com.gta2.android.dualscreen.DualScreen
import com.gta2.android.dualscreen.DualScreenPanels
import com.gta2.android.dualscreen.HudContent
import com.gta2.android.dualscreen.HudContentListener
import com.gta2.android.dualscreen.PanelStyle
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicLong

/**
 * The multi-touch gamepad over the game, with a pad for each control mode (menus, on foot, in a car).
 *
 * The layout, hit tests and stick maths are pure (ControlsLayout, TouchButtons, StickInput); this view gathers touches,
 * sends what changed, and hands the look to the renderer.
 */
// Only ever created in code, never inflated from XML.
@SuppressLint("ViewConstructor")
class TouchControlsOverlay(
    context: Context,
    private val onOpenSettings: () -> Unit,
) : View(context) {

    private var config = OverlayConfig.DEFAULT
    private var pad = Pad.MENU

    // Null until the view has a size.
    private var layout: ControlsLayout? = null

    // How far the compact strip moved to centre on its dual-screen panel.
    private var stripShift = 0f

    private sealed interface StickTouch {
        data object Idle : StickTouch

        /** One per pointer id, made up front: a touch must not allocate. */
        class Held(val pointer: Int) : StickTouch
    }

    private val heldBy = Array(MAX_POINTERS) { StickTouch.Held(it) }
    private var stick: StickTouch = StickTouch.Idle

    // Where the stick's pointer last was; read only while it is held.
    private var stickAt = Point(0f, 0f)
    private var knob = Point(0f, 0f)
    private var drive = StickDrive.RELEASED
    private val trackRect = RectF()

    private var held = HeldButtons.NONE

    // The button each pointer id holds down, indexed by pointer id.
    private val buttonPointers = arrayOfNulls<ButtonId>(MAX_POINTERS)

    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG)
    private val strokePaint =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            style = Paint.Style.STROKE
            strokeWidth = 3f
        }
    private val textPaint =
        Paint(Paint.ANTI_ALIAS_FLAG).apply {
            textAlign = Paint.Align.CENTER
            color = Color.WHITE
            isFakeBoldText = true
        }
    private val bevelPx = (3f * resources.displayMetrics.density).coerceAtLeast(2f)

    /** The game's own lettering and HUD graphics, once loaded from the player's style file; null = plain look. */
    var gameStyle: GameStyle? = null
        set(value) {
            field = value
            redrawAll()
        }

    private val spritePaint = Paint().apply { isFilterBitmap = false }
    private val spriteDst = RectF()
    private val ringOval = RectF()

    // Laid out again only when the controls' layout or the HUD content changed.
    private val panels = DualScreenPanels()
    private var panelsStale = true
    private val stickBounds = Box()
    private val buttonsBounds = Box()

    private var hudContent = HudContent.UNKNOWN

    // The renderer's latest HUD content, written on the game's thread and read on the UI thread; at most one
    // hand-over to the UI thread waits at a time.
    private val latestHudContent = AtomicLong(HudContent.UNKNOWN.bits)
    private val hudContentPosted = AtomicBoolean(false)
    private val applyHudContent = Runnable {
        hudContentPosted.set(false)
        setHudContent(HudContent(latestHudContent.get()))
    }

    /**
     * Takes the HUD content the renderer measured; any thread (the dual-screen slice calls it on the game's thread).
     */
    internal val hudContentListener = HudContentListener { content ->
        latestHudContent.set(content.bits)
        if (hudContentPosted.compareAndSet(false, true)) post(applyHudContent)
    }

    /** The player's settings for the controls. */
    internal fun configure(next: OverlayConfig) {
        val walkChanged = next.walk != config.walk
        config = next
        relayout()
        if (walkChanged) releaseStick()
        redrawAll()
    }

    /** The game switched control modes. */
    fun onControlMode(mode: ControlMode) {
        val next = Pad.of(mode)
        when (onModeChange(pad, next)) {
            ModeChange.KEEP -> return
            ModeChange.RELEASE_ALL -> {
                pad = next
                releaseAll()
            }
            ModeChange.REAIM_STICK -> {
                pad = next
                if (stick is StickTouch.Held) aimStick()
            }
        }
        redrawAll()
    }

    private fun setHudContent(content: HudContent) {
        if (content == hudContent) return
        hudContent = content
        panelsStale = true
        if (showsDualScreenPanels()) redrawAll()
    }

    private fun orientation(): Orientation = Orientation.of(width, height)

    private fun oriented(): OrientedControls = config.of(orientation())

    private fun scheme(): ControlScheme = oriented().scheme

    private fun stickKind(): StickKind = stickKind(pad, config.walk, scheme())

    private fun shown(): Array<ButtonId> = shownButtons(pad, config.walk, scheme())

    private fun showsDualScreenPanels(): Boolean =
        when (config.portraitPanels) {
            PortraitPanels.OFF -> false
            PortraitPanels.DUAL_SCREEN ->
                when (orientation()) {
                    Orientation.LANDSCAPE -> false
                    Orientation.PORTRAIT ->
                        when (pad) {
                            Pad.MENU -> false
                            Pad.ON_FOOT,
                            Pad.IN_CAR -> true
                        }
                }
        }

    override fun onSizeChanged(w: Int, h: Int, oldw: Int, oldh: Int) {
        super.onSizeChanged(w, h, oldw, oldh)
        relayout()
        redrawAll()
    }

    private fun relayout() {
        if (width <= 0 || height <= 0) return
        val next = layoutControls(width, height, oriented().scale, scheme())
        layout = next
        stripShift = 0f
        val s = next.stick
        trackRect.set(s.track.x - s.halfW, s.track.y - s.halfH, s.track.x + s.halfW, s.track.y + s.halfH)
        if (stick is StickTouch.Idle) knob = s.centre
        textPaint.textSize = next.unit * LABEL_UNITS
        panelsStale = true
    }

    private fun drawGta2Panel(canvas: Canvas, box: Box, look: PanelLook) {
        val b = bevelPx
        fillPaint.color = look.fill
        canvas.drawRect(box.left, box.top, box.right, box.bottom, fillPaint)

        // GTA2 PC-style 3D metallic bevel (top/left highlight, bottom/right shadow)
        fillPaint.color = look.highlight
        canvas.drawRect(box.left, box.top, box.right, box.top + b, fillPaint)
        canvas.drawRect(box.left, box.top, box.left + b, box.bottom, fillPaint)

        fillPaint.color = look.shadow
        canvas.drawRect(box.left, box.bottom - b, box.right, box.bottom, fillPaint)
        canvas.drawRect(box.right - b, box.top, box.right, box.bottom, fillPaint)

        strokePaint.color = Color.argb(230, 8, 10, 14)
        strokePaint.strokeWidth = 2f
        canvas.drawRect(box.left + 1f, box.top + 1f, box.right - 1f, box.bottom - 1f, strokePaint)
        strokePaint.strokeWidth = 3f
    }

    /** [buttons]' boxes into [out]: left, top, right, bottom per button. */
    private fun writeButtonBoxes(layout: ControlsLayout, buttons: Array<ButtonId>, out: FloatArray) {
        check(buttons.size * 4 <= out.size) { "${buttons.size} buttons, room for ${out.size / 4}" }
        for (i in buttons.indices) {
            val p = layout[buttons[i]]
            val cy = p.centreY(stripShift)
            out[i * 4] = p.cx - p.shape.extentX
            out[i * 4 + 1] = cy - p.shape.extentY
            out[i * 4 + 2] = p.cx + p.shape.extentX
            out[i * 4 + 3] = cy + p.shape.extentY
        }
    }

    private fun includeButtons(layout: ControlsLayout, box: Box, buttons: Array<ButtonId>): Box {
        for (id in buttons) {
            val p = layout[id]
            val cy = p.centreY(stripShift)
            box.include(p.cx - p.shape.extentX, cy - p.shape.extentY, p.cx + p.shape.extentX, cy + p.shape.extentY)
        }
        return box
    }

    /** The box holding all of [buttons] (at least one), in [out]. */
    private fun boundsOf(layout: ControlsLayout, buttons: Array<ButtonId>, out: Box): Box {
        check(buttons.isNotEmpty()) { "bounds of no buttons" }
        val p = layout[buttons[0]]
        val cy = p.centreY(stripShift)
        out.set(p.cx - p.shape.extentX, cy - p.shape.extentY, p.cx + p.shape.extentX, cy + p.shape.extentY)
        return includeButtons(layout, out, buttons)
    }

    // Panels wrap the controls they hold, so they follow the touch-controls scale.
    private fun layOutPanels(layout: ControlsLayout, w: Float, h: Float) {
        val padPx = layout.unit * PANEL_PAD_UNITS
        val s = layout.stick
        stripShift = 0f
        stickBounds.set(s.centre.x - s.radius, s.centre.y - s.radius, s.centre.x + s.radius, s.centre.y + s.radius)
        when (layout.scheme) {
            ControlScheme.COMPACT -> {
                val strip = boundsOf(layout, COMPACT_STRIP, buttonsBounds)
                val stripCentre = (strip.top + strip.bottom) / 2f
                val thumbs = includeButtons(layout, stickBounds, COMPACT_THUMBS)
                DualScreen.layOutCompact(w, h, padPx, strip.bottom - strip.top, thumbs, hudContent, panels)
                // The strip sheet may grow; keep its buttons centred in it.
                stripShift = (panels.firstSheet.top + panels.firstSheet.bottom) / 2f - stripCentre
            }
            ControlScheme.CLASSIC -> {
                // Union of the 2D stick and the steering slider, so the panel doesn't jump between on foot and in car.
                stickBounds.include(trackRect.left, trackRect.top, trackRect.right, trackRect.bottom)
                val buttons = boundsOf(layout, GAME_BUTTONS, buttonsBounds)
                DualScreen.layOutClassic(w, h, padPx, stickBounds, buttons, hudContent, panels)
            }
        }
    }

    private fun drawDualScreenPanels(canvas: Canvas) {
        // HUD quadrant fills are cleared in GL behind the HUD; only their bevels are drawn here.
        drawGta2Panel(canvas, panels.hudLeft, PanelLook.HUD_LEFT)
        drawGta2Panel(canvas, panels.hudRight, PanelLook.HUD_RIGHT)
        drawGta2Panel(canvas, panels.firstSheet, PanelLook.of(panels.firstSheetStyle))
        drawGta2Panel(canvas, panels.buttonsSheet, PanelLook.BUTTONS)
    }

    // The game's renderer draws the controls over each frame (port/controls/controls_layer.h): this view only takes
    // touches and never draws, so Android has nothing to redraw while playing. The look goes as two textures when it
    // changes: everything but the knob with the buttons released, and the buttons' part pressed. A press then sends
    // which buttons are held and a stick move sends the knob's position, never pixels.
    private var released: Bitmap? = null
    private var pressed: Bitmap? = null
    private val releasedCanvas = Canvas()
    private val pressedCanvas = Canvas()
    private val buttonBoxes = FloatArray(MAX_CONTROL_BUTTONS * 4)
    private var publishPending = false
    private val publishTask = Runnable {
        publishPending = false
        publishLayer()
    }
    private val redrawTask = Runnable { redrawAll() }
    private val uploads = ControlsLayerUploads(onFreedAfterRefusal = Runnable { post(redrawTask) })

    // The buttons the renderer's pressed layer holds, in its box order, and the mask last sent for them.
    private var publishedButtons = NO_BUTTONS
    private var sentPressedMask = 0

    /** Runs a call on the game's thread (GameThread.post). */
    var onGameThread: ((Runnable) -> Unit)? = null

    init {
        setWillNotDraw(true)
    }

    /** Something other than the knob or a press changed: redraw the controls' look and send it, once per UI pass. */
    private fun redrawAll() {
        if (publishPending) return
        publishPending = true
        post(publishTask)
    }

    // Lays out, then draws, then pushes: the dual-screen panels place the compact strip before anything is drawn.
    private fun publishLayer() {
        val toGameThread = onGameThread ?: return
        val layout = layout ?: return
        if (width <= 0 || height <= 0) return
        // While both uploads wait for the game's thread, the uploads ask for this redraw again once one is taken.
        val upload = uploads.claim() ?: return
        val w = width
        val h = height
        // The renderer takes new HUD quadrants with the look drawn around them, on its own thread.
        if (isVisible && showsDualScreenPanels()) {
            if (panelsStale) {
                layOutPanels(layout, w.toFloat(), h.toFloat())
                panelsStale = false
                upload.keepHudPanels(panels.hudLeft, panels.hudRight)
            } else {
                upload.keepHudPanelsAsSent()
            }
        } else {
            stripShift = 0f
            panelsStale = true
            upload.keepHudPanelsAsSent()
        }

        val base = released?.takeIf { it.width == w && it.height == h } ?: createBitmap(w, h).also { released = it }
        base.eraseColor(Color.TRANSPARENT)
        if (isVisible) {
            releasedCanvas.setBitmap(base)
            drawBase(releasedCanvas, layout, Look.RELEASED)
        }
        upload.keepReleased(base)

        val buttons = if (isVisible) shown() else NO_BUTTONS
        writeButtonBoxes(layout, buttons, buttonBoxes)
        val region = upload.region
        if (region.fill(buttonBoxes, buttons.size, BUTTON_OUTLINE_PX, w, h)) {
            publishedButtons = buttons
            val look = pressedBitmap(region.width, region.height)
            look.eraseColor(Color.TRANSPARENT)
            pressedCanvas.setBitmap(look)
            pressedCanvas.withTranslation(-region.left.toFloat(), -region.top.toFloat()) {
                drawBase(this, layout, Look.PRESSED)
            }
            sentPressedMask = pressedMask()
            upload.keepPressed(look, sentPressedMask)
        } else {
            publishedButtons = NO_BUTTONS
            sentPressedMask = 0
            upload.keepNoPressed()
        }
        uploads.send(upload, toGameThread)
        syncKnob()
    }

    /** A bitmap of [w] x [h], reusing the last one's memory when it is big enough. */
    private fun pressedBitmap(w: Int, h: Int): Bitmap {
        val kept = pressed
        if (kept != null && kept.allocationByteCount >= w * h * 4) {
            if (kept.width != w || kept.height != h) kept.reconfigure(w, h, Bitmap.Config.ARGB_8888)
            return kept
        }
        return createBitmap(w, h).also { pressed = it }
    }

    /** Bit i set while the i-th published button is held. */
    private fun pressedMask(): Int {
        var mask = 0
        for (i in publishedButtons.indices) {
            if (publishedButtons[i] in held) mask = mask or (1 shl i)
        }
        return mask
    }

    /** A button was pressed or released: tell the renderer which are held (no redraw). */
    private fun syncPressed() {
        val mask = pressedMask()
        if (mask == sentPressedMask) return
        sentPressedMask = mask
        ControlsNative.setControlsPressed(mask)
    }

    private fun syncKnob() {
        val layout = layout
        if (!isVisible || layout == null) {
            ControlsNative.hideControlsKnob()
            return
        }
        val r =
            when (stickKind()) {
                StickKind.NONE -> 0f
                StickKind.ANALOG,
                StickKind.KEYS -> discKnobRadius(layout.stick)
                StickKind.SLIDER -> sliderKnobRadius(layout.stick)
            }
        if (r > 0f) {
            val color = Color.argb((alpha255() * 0.85f).toInt(), 255, 196, 40)
            ControlsNative.setControlsKnob(knob.x, knob.y, r, color)
        } else {
            ControlsNative.hideControlsKnob()
        }
    }

    private fun alpha255(): Int = (oriented().opacity * 255).toInt()

    override fun onVisibilityChanged(changedView: View, visibility: Int) {
        super.onVisibilityChanged(changedView, visibility)
        redrawAll()
    }

    /** Everything but the knob, with every button in [look]. */
    private fun drawBase(canvas: Canvas, layout: ControlsLayout, look: Look) {
        if (showsDualScreenPanels()) drawDualScreenPanels(canvas)
        val a = alpha255()
        val s = layout.stick
        val c = s.centre
        when (stickKind()) {
            StickKind.NONE -> Unit
            StickKind.ANALOG,
            StickKind.KEYS -> {
                setStickPaints(a)
                canvas.drawCircle(c.x, c.y, s.radius, fillPaint)
                drawBevelRing(canvas, c.x, c.y, s.radius, a)
                for (i in ArrowDirection.entries.indices) {
                    drawArrow(
                        canvas,
                        c.x,
                        c.y,
                        ArrowDirection.entries[i],
                        s.radius * 0.76f,
                        s.radius * 0.3f,
                        a,
                        Fallback.NONE,
                    )
                }
            }
            StickKind.SLIDER -> {
                setStickPaints(a)
                canvas.drawRoundRect(trackRect, s.halfH, s.halfH, fillPaint)
                canvas.drawRoundRect(trackRect, s.halfH, s.halfH, strokePaint)

                val arrowInset = s.halfW - s.halfH * 0.65f
                val arrowAlpha = (a * 0.75f).toInt()
                drawArrow(canvas, c.x, c.y, ArrowDirection.LEFT, arrowInset, s.halfH * 0.7f, arrowAlpha, Fallback.GLYPH)
                drawArrow(
                    canvas,
                    c.x,
                    c.y,
                    ArrowDirection.RIGHT,
                    arrowInset,
                    s.halfH * 0.7f,
                    arrowAlpha,
                    Fallback.GLYPH,
                )
            }
        }

        for (id in shown()) {
            drawButton(canvas, layout, id, a, look)
        }
    }

    private fun setStickPaints(a: Int) {
        fillPaint.color = Color.argb((a * 0.35f).toInt(), 20, 20, 28)
        strokePaint.color = Color.argb(a, 220, 220, 240)
    }

    private fun drawButton(canvas: Canvas, layout: ControlsLayout, id: ButtonId, a: Int, look: Look) {
        val p = layout[id]
        val shape = p.shape
        val cx = p.cx
        val cy = p.centreY(stripShift)
        val halfW = shape.extentX
        val halfH = shape.extentY
        spriteDst.set(cx - halfW, cy - halfH, cx + halfW, cy + halfH)
        val face = gameStyle?.pressedFace
        if (look == Look.PRESSED && face != null) {
            spritePaint.alpha = a
            canvas.drawBitmap(face, null, spriteDst, spritePaint)
        } else {
            fillPaint.color =
                when (look) {
                    Look.PRESSED -> Color.argb(a, 255, 180, 30)
                    Look.RELEASED -> ((a * 0.55f).toInt() shl 24) or id.tint
                }
            when (shape) {
                is Shape.Circle -> canvas.drawCircle(cx, cy, shape.r, fillPaint)
                is Shape.Rect -> canvas.drawRoundRect(spriteDst, halfH * 0.35f, halfH * 0.35f, fillPaint)
            }
        }
        when (shape) {
            is Shape.Circle -> drawBevelRing(canvas, cx, cy, shape.r, a)
            is Shape.Rect -> drawBevelRect(canvas, cx - halfW, cy - halfH, cx + halfW, cy + halfH, a)
        }

        when (val label = id.face) {
            is ButtonFace.Arrow -> drawArrow(canvas, cx, cy, label.direction, 0f, halfH * 0.9f, a, Fallback.GLYPH)
            is ButtonFace.Label -> {
                val text =
                    when (pad) {
                        Pad.IN_CAR -> label.inCar
                        Pad.MENU,
                        Pad.ON_FOOT -> label.text
                    }
                val font = gameStyle?.labelFont
                if (font != null) {
                    // Fill most of the button without touching its edge, and keep the label more opaque than the
                    // button so it stays readable at low opacity settings.
                    val maxWidth =
                        when (shape) {
                            is Shape.Circle -> halfW * 1.75f
                            is Shape.Rect -> halfW * 1.85f
                        }
                    val maxHeight =
                        when (shape) {
                            is Shape.Circle -> halfH * 0.8f
                            is Shape.Rect -> halfH * 1.3f
                        }
                    font.drawFitted(canvas, text, cx, cy, maxWidth, maxHeight, (a * 1.4f).toInt().coerceAtMost(255))
                } else {
                    textPaint.alpha = a
                    canvas.drawText(text, cx, cy - (textPaint.descent() + textPaint.ascent()) / 2f, textPaint)
                }
            }
        }
    }

    private fun drawBevelRect(canvas: Canvas, left: Float, top: Float, right: Float, bottom: Float, a: Int) {
        strokePaint.color = Color.argb(a, 225, 225, 240)
        canvas.drawLine(left, bottom, left, top, strokePaint)
        canvas.drawLine(left, top, right, top, strokePaint)
        strokePaint.color = Color.argb(a, 70, 74, 92)
        canvas.drawLine(right, top, right, bottom, strokePaint)
        canvas.drawLine(right, bottom, left, bottom, strokePaint)
    }

    // Lit from the top left like the game's HUD bevels: light upper-left half, dark lower-right half.
    private fun drawBevelRing(canvas: Canvas, cx: Float, cy: Float, r: Float, a: Int) {
        ringOval.set(cx - r, cy - r, cx + r, cy + r)
        strokePaint.color = Color.argb(a, 225, 225, 240)
        canvas.drawArc(ringOval, 135f, 180f, false, strokePaint)
        strokePaint.color = Color.argb(a, 70, 74, 92)
        canvas.drawArc(ringOval, 315f, 180f, false, strokePaint)
    }

    /** The HUD arrow sprite [distance] from the centre, pointing [direction]. */
    private fun drawArrow(
        canvas: Canvas,
        cx: Float,
        cy: Float,
        direction: ArrowDirection,
        distance: Float,
        height: Float,
        a: Int,
        fallback: Fallback,
    ) {
        val angle = direction.degrees
        val arrow = gameStyle?.arrow
        if (arrow == null) {
            when (fallback) {
                Fallback.NONE -> Unit
                Fallback.GLYPH -> {
                    val rad = Math.toRadians(angle.toDouble())
                    val x = cx + distance * kotlin.math.sin(rad).toFloat()
                    val y = cy - distance * kotlin.math.cos(rad).toFloat()
                    textPaint.alpha = a
                    canvas.drawText(direction.glyph, x, y - (textPaint.descent() + textPaint.ascent()) / 2f, textPaint)
                }
            }
            return
        }
        val width = height * arrow.width / arrow.height
        spritePaint.alpha = a
        spriteDst.set(cx - width / 2f, cy - distance - height / 2f, cx + width / 2f, cy - distance + height / 2f)
        canvas.withRotation(angle, cx, cy) { drawBitmap(arrow, null, spriteDst, spritePaint) }
    }

    /** The overlay's one click: the settings button (also what accessibility services trigger). */
    override fun performClick(): Boolean {
        super.performClick()
        onOpenSettings()
        return true
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val action = event.actionMasked
        val idx = event.actionIndex
        val pid = event.getPointerId(idx)
        check(pid in 0 until MAX_POINTERS) { "pointer id $pid, the overlay tracks 0 until $MAX_POINTERS" }
        val layout = layout ?: return true

        when (action) {
            MotionEvent.ACTION_DOWN,
            MotionEvent.ACTION_POINTER_DOWN -> {
                val x = event.getX(idx)
                val y = event.getY(idx)
                val id = buttonAt(shown(), layout, stripShift, x, y)
                if (id != null) {
                    when (val pressed = id.action) {
                        ButtonAction.OpenSettings -> performClick()
                        is ButtonAction.Key -> holdButton(id, pressed.key, pid)
                    }
                    return true
                }
                if (stick is StickTouch.Idle && stickKind() != StickKind.NONE && layout.stickZone.contains(x, y)) {
                    stick = heldBy[pid]
                    stickAt = Point(x, y)
                    aimStick()
                    syncKnob()
                    return true
                }
            }

            MotionEvent.ACTION_MOVE -> {
                val s = stick
                if (s is StickTouch.Held && stickKind() != StickKind.NONE) {
                    val pIdx = event.findPointerIndex(s.pointer)
                    if (pIdx >= 0) {
                        stickAt = Point(event.getX(pIdx), event.getY(pIdx))
                        aimStick()
                        syncKnob() // only the knob moved: the overlay itself is not redrawn
                    }
                }
            }

            MotionEvent.ACTION_UP,
            MotionEvent.ACTION_POINTER_UP,
            MotionEvent.ACTION_CANCEL -> {
                val s = stick
                if (action == MotionEvent.ACTION_CANCEL || (s is StickTouch.Held && s.pointer == pid)) {
                    releaseStick()
                }
                val id = buttonPointers[pid]
                if (id != null) {
                    buttonPointers[pid] = null
                    held -= id
                    ControlsNative.keyUp(keyOf(id))
                    syncPressed()
                }
                if (action == MotionEvent.ACTION_CANCEL) {
                    releaseAll()
                }
            }
        }
        return true
    }

    private fun holdButton(id: ButtonId, key: GameKey, pid: Int) {
        held += id
        buttonPointers[pid] = id
        ControlsNative.keyDown(key)
        syncPressed()
    }

    private fun keyOf(id: ButtonId): GameKey =
        when (val action = id.action) {
            is ButtonAction.Key -> action.key
            ButtonAction.OpenSettings -> error("$id opens the settings and is never held")
        }

    /** The stick's pointer is at [stickAt]: move the knob and send what changed. */
    private fun aimStick() {
        val stickGeometry = layout?.stick ?: return
        val kind = stickKind()
        knob = stickKnob(kind, stickGeometry, stickAt)
        val next = stickDrive(kind, stickGeometry, stickAt)
        ControlsNative.changeDirection(drive.direction, next.direction)
        when (next.analog) {
            Analog.KNOB -> {
                val n = stickGeometry.normalised(knob)
                ControlsNative.stickAt(n.x, n.y)
            }
            Analog.OFF ->
                when (drive.analog) {
                    Analog.KNOB -> ControlsNative.stickReleased()
                    Analog.OFF -> Unit
                }
        }
        drive = next
    }

    private fun releaseStick() {
        stick = StickTouch.Idle
        layout?.let { knob = it.stick.centre }
        ControlsNative.changeDirection(drive.direction, Direction.NONE)
        drive = StickDrive.RELEASED
        ControlsNative.stickReleased()
        syncKnob()
    }

    fun releaseAll() {
        releaseStick()
        for (pid in buttonPointers.indices) {
            val id = buttonPointers[pid] ?: continue
            buttonPointers[pid] = null
            ControlsNative.keyUp(keyOf(id))
        }
        held = HeldButtons.NONE
        syncPressed()
    }
}

/** Which look the buttons are drawn in. */
private enum class Look {
    RELEASED,
    PRESSED,
}

/** What an arrow shows without the game's arrow sprite. */
private enum class Fallback {
    NONE,
    GLYPH,
}

/** A dual-screen panel's colours, toned toward grey and darkened so they sit quietly next to the game at night. */
private enum class PanelLook(val fill: Int, val highlight: Int, val shadow: Int) {
    // HUD quadrant fills are cleared in GL.
    HUD_LEFT(Color.TRANSPARENT, muted(255, 120, 110), muted(40, 6, 10)),
    HUD_RIGHT(Color.TRANSPARENT, muted(110, 160, 255), muted(6, 14, 40)),
    STICK(muted(22, 74, 90), muted(95, 190, 210), muted(6, 26, 34)),
    BUTTONS(muted(46, 53, 69), muted(135, 148, 175), muted(18, 22, 30)),
    STRIP(muted(34, 78, 58), muted(110, 185, 145), muted(14, 34, 24));

    companion object {
        fun of(style: PanelStyle): PanelLook =
            when (style) {
                PanelStyle.STICK -> STICK
                PanelStyle.BUTTONS -> BUTTONS
                PanelStyle.STRIP -> STRIP
            }
    }
}

// Not private: the enum's entries call it, and lint refuses synthetic accessors.
internal fun muted(r: Int, g: Int, b: Int): Int {
    val luma = 0.299f * r + 0.587f * g + 0.114f * b
    fun channel(c: Int) = ((luma + (c - luma) * PANEL_SATURATION) * PANEL_BRIGHTNESS).toInt().coerceIn(0, 255)
    return Color.argb(255, channel(r), channel(g), channel(b))
}

private val NO_BUTTONS = emptyArray<ButtonId>()

// MotionEvent pointer ids run 0..31 (frameworks/native's MAX_POINTER_ID).
private const val MAX_POINTERS = 32

// How far a button's outline reaches past its box (bevel strokes are 3 px wide, centred on the edge).
private const val BUTTON_OUTLINE_PX = 2f

private const val LABEL_UNITS = 0.40f
private const val PANEL_SATURATION = 0.4f
private const val PANEL_BRIGHTNESS = 0.75f
