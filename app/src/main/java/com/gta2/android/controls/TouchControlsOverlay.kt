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
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicLong
import androidx.core.graphics.createBitmap
import androidx.core.graphics.withRotation
import androidx.core.graphics.withTranslation
import androidx.core.view.isVisible
import com.gta2.android.dualscreen.Box
import com.gta2.android.dualscreen.DualScreenLayout
import com.gta2.android.dualscreen.DualScreenNative
import com.gta2.android.dualscreen.DualScreenPanels
import com.gta2.android.dualscreen.HudContent
import com.gta2.android.dualscreen.PanelStyle
import kotlin.math.abs
import kotlin.math.hypot
import kotlin.math.min

/**
 * Context-aware multi-touch virtual gamepad overlay for GTA2:
 * - MODE_MENU (0): Clean D-Pad + OK / BACK + OPT
 * - MODE_ON_FOOT (1): 2D 8-way stick (or horizontal steer + GO/REV when disabled) + FIRE/JUMP/CAR/HORN/W-/W+
 * - MODE_IN_CAR (2): Horizontal Dreamcast steer slider + GAS/BRK/HBRK/EXIT/FIRE/HORN/W-/W+
 */
// Only ever created in code, never inflated from XML.
@SuppressLint("ViewConstructor")
class TouchControlsOverlay(
    context: Context,
    private val onOpenSettings: () -> Unit
) : View(context) {


    var overlayAlpha: Float = 0.30f
        set(value) {
            field = value.coerceIn(0.15f, 1.0f)
            redrawAll()
        }

    var controlsScale: Float = 0.75f
        set(value) {
            field = value.coerceIn(0.40f, 1.30f)
            if (width > 0 && height > 0) {
                layoutControls(width, height)
            }
            redrawAll()
        }

    var modern8WayWalk: Boolean = true
        set(value) {
            if (field != value) {
                field = value
                releaseStick()
                redrawAll()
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
                        ControlsNative.setStick(0f, 0f, false)
                    }
                    updateStick(lastStickTouchX, lastStickTouchY)
                }
                redrawAll()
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
        // Half-size of a rectangular button; 0 means round (radius r).
        var halfW: Float = 0f,
        var halfH: Float = 0f,
        var pressed: Boolean = false,
        // Menu D-pad buttons show an arrow instead of their label.
        val arrow: ArrowDirection? = null
    ) {
        val extentX: Float get() = if (halfW > 0f) halfW else r
        val extentY: Float get() = if (halfW > 0f) halfH else r
    }

    private val menuButtons = arrayOf(
        ActionButton("m_up", "^", InputMapper.DIK_UP, 0x26, arrow = ArrowDirection.UP),
        ActionButton("m_down", "v", InputMapper.DIK_DOWN, 0x28, arrow = ArrowDirection.DOWN),
        ActionButton("m_left", "<", InputMapper.DIK_LEFT, 0x25, arrow = ArrowDirection.LEFT),
        ActionButton("m_right", ">", InputMapper.DIK_RIGHT, 0x27, arrow = ArrowDirection.RIGHT),
        ActionButton("m_ok", "OK", InputMapper.DIK_RETURN, 0x0D, 13, tintR = 20, tintG = 90, tintB = 40),
        ActionButton("m_back", "BACK", InputMapper.DIK_ESCAPE, 0x1B, 27, tintR = 110, tintG = 28, tintB = 28),
        ActionButton("m_cfg", "OPT", 0, 0, 0, isSettings = true)
    )

    private val gameButtons = arrayOf(
        ActionButton("go", "GO", InputMapper.DIK_UP, 0x26, tintR = 20, tintG = 90, tintB = 40),
        ActionButton("rev", "REV", InputMapper.DIK_DOWN, 0x28, tintR = 110, tintG = 28, tintB = 28),
        ActionButton("fire", "FIRE", InputMapper.DIK_LCONTROL, 0x11, tintR = 130, tintG = 65, tintB = 18),
        ActionButton("jump", "JUMP", InputMapper.DIK_SPACE, 0x20, 32),
        ActionButton("car", "CAR", InputMapper.DIK_RETURN, 0x0D, 13, tintR = 25, tintG = 65, tintB = 115),
        ActionButton("horn", "HORN", InputMapper.DIK_TAB, 0x09, 9),
        ActionButton("wprev", "W-", InputMapper.DIK_Z, 0x5A, 'z'.code),
        ActionButton("wnext", "W+", InputMapper.DIK_X, 0x58, 'x'.code),
        ActionButton("esc", "ESC", InputMapper.DIK_ESCAPE, 0x1B, 27),
        // F6: the game's pause toggle (Player::Hud_Controls).
        ActionButton("pause", "PAUSE", InputMapper.DIK_F6, 0x75),
        ActionButton("cfg", "OPT", 0, 0, 0, isSettings = true)
    )

    // The button sets a mode shows, built once (a touch must not allocate).
    private val compactButtons = gameButtons.filter { it.id != "go" && it.id != "rev" }.toTypedArray()
    private val walkButtons = gameButtons.filter { it.id != "go" }.toTypedArray()
    private val noButtons = emptyArray<ActionButton>()
    private val stripButtons = gameButtons.filter { it.id in COMPACT_STRIP_IDS }.toTypedArray()
    private val thumbButtons = gameButtons.filter { it.id in COMPACT_THUMB_IDS }.toTypedArray()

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
                redrawAll()
            }
        }

    private var dirLeft = false
    private var dirRight = false
    private var dirUp = false
    private var dirDown = false

    // The button each pointer id holds down, indexed by pointer id.
    private val buttonPointers = arrayOfNulls<ActionButton>(MAX_POINTERS)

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

    /** The game's own lettering and HUD graphics, once loaded from the player's style file; null = plain look. */
    var gameStyle: GameStyle? = null
        set(value) {
            field = value
            redrawAll()
        }

    private val spritePaint = Paint().apply { isFilterBitmap = false }
    private val spriteDst = RectF()
    private val ringOval = RectF()

    var dualScreenEnabled: Boolean = false
        set(value) {
            if (field != value) {
                field = value
                redrawAll()
            }
        }

    var portraitScheme: ControlScheme = ControlScheme.CLASSIC
        set(value) {
            if (field != value) {
                field = value
                if (width > 0 && height > 0) layoutControls(width, height)
                redrawAll()
            }
        }

    var landscapeScheme: ControlScheme = ControlScheme.CLASSIC
        set(value) {
            if (field != value) {
                field = value
                if (width > 0 && height > 0) layoutControls(width, height)
                redrawAll()
            }
        }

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

    /** Takes the HUD content the renderer measured; any thread (DualScreenNative calls it on the game's thread). */
    internal val hudContentListener = DualScreenNative.HudContentListener { left, right ->
        latestHudContent.set(HudContent(left, right).bits)
        if (hudContentPosted.compareAndSet(false, true)) post(applyHudContent)
    }

    private fun setHudContent(content: HudContent) {
        if (content == hudContent) return
        hudContent = content
        panelsStale = true
        if (showsDualScreenPanels()) redrawAll()
    }

    private fun showsDualScreenPanels(): Boolean = dualScreenEnabled && height > width && controlMode != ControlMode.MENU

    private fun isPortraitCompact(): Boolean =
        if (height > width) portraitScheme == ControlScheme.COMPACT else landscapeScheme == ControlScheme.COMPACT

    private fun use2DStick(): Boolean =
        (controlMode == ControlMode.ON_FOOT && modern8WayWalk) ||
            (controlMode == ControlMode.IN_CAR && isPortraitCompact())

    private fun activeButtons(): Array<ActionButton> {
        if (controlMode == ControlMode.MENU) return menuButtons
        if (isPortraitCompact()) return compactButtons
        // In 8-way walk mode, left stick handles forward/turning; keep REV to back up
        if (controlMode == ControlMode.ON_FOOT && modern8WayWalk) return walkButtons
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
        redrawAll()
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
                this.cx = cx; this.cy = cy; this.r = r; halfW = 0f; halfH = 0f
            }
        }
        fun setMenuBtn(id: String, cx: Float, cy: Float, r: Float) {
            menuButtons.first { it.id == id }.apply {
                this.cx = cx; this.cy = cy; this.r = r; halfW = 0f; halfH = 0f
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
            val stripHalfH = rStrip
            val stripY = thumbsTop - unit * PANEL_PAD_UNITS * 2f - stripHalfH
            COMPACT_STRIP_ORDER.forEachIndexed { i, id ->
                setGameBtn(id, w * (i + 0.5f) / COMPACT_STRIP_ORDER.size, stripY, rStrip)
            }
            // Rectangles fit their labels better than circles in this narrow row; sized from the control
            // unit like everything else, so they follow the touch-controls scale.
            for (b in gameButtons) {
                if (b.id in COMPACT_STRIP_IDS) {
                    b.halfW = rStrip * 1.5f
                    b.halfH = stripHalfH
                }
            }
        } else if (isPortrait) {
            // In portrait, stack OPT, ESC and PAUSE on the right above JUMP
            setGameBtn("cfg", jumpX, jumpY - unit * 1.95f, rSmall * 0.88f)
            setGameBtn("esc", jumpX, jumpY - unit * 3.55f, rSmall * 0.88f)
            setGameBtn("pause", jumpX, jumpY - unit * 5.15f, rSmall * 0.88f)
        } else {
            // ESC, PAUSE and OPT side by side at bottom centre, clear of city names and corner HUDs
            setGameBtn("esc", w * 0.5f - unit * 1.6f, bottomY, rSmall * 0.88f)
            setGameBtn("pause", w * 0.5f, bottomY, rSmall * 0.88f)
            setGameBtn("cfg", w * 0.5f + unit * 1.6f, bottomY, rSmall * 0.88f)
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
        panelsStale = true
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

    /** [buttons]' boxes into [out]: left, top, right, bottom per button. */
    private fun writeButtonBoxes(buttons: Array<ActionButton>, out: FloatArray) {
        check(buttons.size * 4 <= out.size) { "${buttons.size} buttons, room for ${out.size / 4}" }
        for (i in buttons.indices) {
            val b = buttons[i]
            out[i * 4] = b.cx - b.extentX
            out[i * 4 + 1] = b.cy - b.extentY
            out[i * 4 + 2] = b.cx + b.extentX
            out[i * 4 + 3] = b.cy + b.extentY
        }
    }

    private fun includeButtons(box: Box, buttons: Array<ActionButton>): Box {
        for (b in buttons) box.include(b.cx - b.extentX, b.cy - b.extentY, b.cx + b.extentX, b.cy + b.extentY)
        return box
    }

    /** The box holding all of [buttons] (at least one), in [out]. */
    private fun boundsOf(buttons: Array<ActionButton>, out: Box): Box {
        check(buttons.isNotEmpty()) { "bounds of no buttons" }
        val first = buttons[0]
        out.set(first.cx - first.extentX, first.cy - first.extentY, first.cx + first.extentX, first.cy + first.extentY)
        return includeButtons(out, buttons)
    }

    private fun hits(b: ActionButton, x: Float, y: Float): Boolean =
        if (b.halfW > 0f) abs(x - b.cx) <= b.halfW * 1.15f && abs(y - b.cy) <= b.halfH * 1.25f else hypot(x - b.cx, y - b.cy) <= b.r * 1.25f

    // Panels wrap the controls they hold, so they follow the touch-controls scale.
    private fun layOutPanels(w: Float, h: Float) {
        val unit = (min(w, h) / 10f) * controlsScale
        val pad = unit * PANEL_PAD_UNITS
        stickBounds.set(stickCx - stickRadius, stickCy - stickRadius, stickCx + stickRadius, stickCy + stickRadius)
        if (isPortraitCompact()) {
            val strip = boundsOf(stripButtons, buttonsBounds)
            val thumbs = includeButtons(stickBounds, thumbButtons)
            DualScreenLayout.compact(w, h, pad, strip.bottom - strip.top, thumbs, hudContent, panels)
            // The strip sheet may grow; keep its buttons centred in it.
            val stripCy = (panels.firstSheet.top + panels.firstSheet.bottom) / 2f
            for (b in stripButtons) b.cy = stripCy
        } else {
            // Union of the 2D stick and the steering slider, so the panel doesn't jump between on foot and in car.
            stickBounds.include(trackRect.left, trackRect.top, trackRect.right, trackRect.bottom)
            DualScreenLayout.classic(w, h, pad, stickBounds, boundsOf(gameButtons, buttonsBounds), hudContent, panels)
        }
    }

    private fun drawDualScreenPanels(canvas: Canvas) {
        // HUD quadrant fills are cleared in GL behind the HUD; only their bevels are drawn here.
        drawGta2Panel(canvas, panels.hudLeft, Color.TRANSPARENT, muted(255, 120, 110), muted(40, 6, 10))
        drawGta2Panel(canvas, panels.hudRight, Color.TRANSPARENT, muted(110, 160, 255), muted(6, 14, 40))
        drawSheet(canvas, panels.firstSheet, panels.firstSheetStyle)
        drawSheet(canvas, panels.buttonsSheet, PanelStyle.BUTTONS)
    }

    private fun drawSheet(canvas: Canvas, box: Box, style: PanelStyle) {
        when (style) {
            PanelStyle.STICK -> drawGta2Panel(canvas, box, muted(22, 74, 90), muted(95, 190, 210), muted(6, 26, 34))
            PanelStyle.BUTTONS -> drawGta2Panel(canvas, box, muted(46, 53, 69), muted(135, 148, 175), muted(18, 22, 30))
            PanelStyle.STRIP -> drawGta2Panel(canvas, box, muted(34, 78, 58), muted(110, 185, 145), muted(14, 34, 24))
        }
    }

    // The game's renderer draws the controls over each frame (port/rendering/controls_layer.h): this view only takes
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
    private var publishedButtons = noButtons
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

    private fun publishLayer() {
        val toGameThread = onGameThread ?: return
        if (width <= 0 || height <= 0) return
        // While both uploads wait for the game's thread, the uploads ask for this redraw again once one is taken.
        val upload = uploads.claim() ?: return
        val w = width
        val h = height
        val base = released?.takeIf { it.width == w && it.height == h } ?: createBitmap(w, h).also { released = it }
        base.eraseColor(Color.TRANSPARENT)
        // The renderer takes new HUD quadrants with the look drawn around them, on its own thread.
        if (isVisible && showsDualScreenPanels() && panelsStale) {
            layOutPanels(w.toFloat(), h.toFloat())
            panelsStale = false
            upload.keepHudPanels(panels.hudLeft, panels.hudRight)
        } else {
            upload.keepHudPanelsAsSent()
        }
        if (isVisible) {
            releasedCanvas.setBitmap(base)
            drawBase(releasedCanvas, pressedLook = false)
        }
        upload.keepReleased(base)

        // After the layout above: the dual-screen layout places the strip buttons.
        val buttons = if (isVisible) activeButtons() else noButtons
        writeButtonBoxes(buttons, buttonBoxes)
        val region = upload.region
        if (region.fill(buttonBoxes, buttons.size, BUTTON_OUTLINE_PX, w, h)) {
            publishedButtons = buttons
            val look = pressedBitmap(region.width, region.height)
            look.eraseColor(Color.TRANSPARENT)
            pressedCanvas.setBitmap(look)
            pressedCanvas.withTranslation(-region.left.toFloat(), -region.top.toFloat()) { drawBase(this, pressedLook = true) }
            sentPressedMask = pressedMask()
            upload.keepPressed(look, sentPressedMask)
        } else {
            publishedButtons = noButtons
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
            if (publishedButtons[i].pressed) mask = mask or (1 shl i)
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
        if (!isVisible || controlMode == ControlMode.MENU) {
            ControlsNative.hideControlsKnob()
            return
        }
        val a = (overlayAlpha * 255).toInt()
        val color = Color.argb((a * 0.85f).toInt(), 255, 196, 40)
        val cy = if (use2DStick()) knobY else stickCy
        val r = if (use2DStick()) stickRadius * 0.40f else stickHalfH * 0.72f
        if (r > 0f) ControlsNative.setControlsKnob(knobX, cy, r, color) else ControlsNative.hideControlsKnob()
    }

    override fun onVisibilityChanged(changedView: View, visibility: Int) {
        super.onVisibilityChanged(changedView, visibility)
        redrawAll()
    }

    /** Everything but the knob; buttons all pressed when [pressedLook], else all released. */
    private fun drawBase(canvas: Canvas, pressedLook: Boolean) {
        if (showsDualScreenPanels()) drawDualScreenPanels(canvas)
        val a = (overlayAlpha * 255).toInt()

        if (controlMode != ControlMode.MENU) {
            fillPaint.color = Color.argb((a * 0.35f).toInt(), 20, 20, 28)
            strokePaint.color = Color.argb(a, 220, 220, 240)

            if (use2DStick()) {
                canvas.drawCircle(stickCx, stickCy, stickRadius, fillPaint)
                drawBevelRing(canvas, stickCx, stickCy, stickRadius, a)
                repeat(4) { quarter ->
                    drawArrow(canvas, stickCx, stickCy, quarter * 90f, stickRadius * 0.76f, stickRadius * 0.3f, a, fallback = null)
                }
            } else {
                canvas.drawRoundRect(trackRect, stickHalfH, stickHalfH, fillPaint)
                canvas.drawRoundRect(trackRect, stickHalfH, stickHalfH, strokePaint)

                val arrowInset = stickHalfW - stickHalfH * 0.65f
                drawArrow(canvas, stickCx, stickCy, 270f, arrowInset, stickHalfH * 0.7f, (a * 0.75f).toInt(), fallback = "<")
                drawArrow(canvas, stickCx, stickCy, 90f, arrowInset, stickHalfH * 0.7f, (a * 0.75f).toInt(), fallback = ">")
            }
        }

        for (b in activeButtons()) {
            drawButton(canvas, b, a, pressedLook)
        }
    }

    private fun drawButton(canvas: Canvas, b: ActionButton, a: Int, pressed: Boolean) {
        val rect = b.halfW > 0f
        val halfW = b.extentX
        val halfH = b.extentY
        val corner = halfH * 0.35f
        val face = gameStyle?.pressedFace
        spriteDst.set(b.cx - halfW, b.cy - halfH, b.cx + halfW, b.cy + halfH)
        if (pressed && face != null) {
            spritePaint.alpha = a
            canvas.drawBitmap(face, null, spriteDst, spritePaint)
        } else {
            fillPaint.color = if (pressed) Color.argb(a, 255, 180, 30) else Color.argb((a * 0.55f).toInt(), b.tintR, b.tintG, b.tintB)
            if (rect) canvas.drawRoundRect(spriteDst, corner, corner, fillPaint) else canvas.drawCircle(b.cx, b.cy, b.r, fillPaint)
        }
        if (rect) drawBevelRect(canvas, b.cx - halfW, b.cy - halfH, b.cx + halfW, b.cy + halfH, a) else drawBevelRing(canvas, b.cx, b.cy, b.r, a)

        val label = displayLabel(b)
        val arrow = b.arrow
        if (arrow != null) {
            drawArrow(canvas, b.cx, b.cy, arrow.degrees, 0f, halfH * 0.9f, a, fallback = label)
            return
        }
        val font = gameStyle?.labelFont
        if (font != null) {
            // Fill most of the button without touching its edge, and keep the label more opaque than the
            // button so it stays readable at low opacity settings.
            val maxHeight = halfH * if (rect) 1.3f else 0.8f
            val maxWidth = halfW * if (rect) 1.85f else 1.75f
            font.drawFitted(canvas, label, b.cx, b.cy, maxWidth, maxHeight, (a * 1.4f).toInt().coerceAtMost(255))
        } else {
            textPaint.alpha = a
            canvas.drawText(label, b.cx, b.cy - (textPaint.descent() + textPaint.ascent()) / 2f, textPaint)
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

    /** The HUD arrow sprite [distance] from the centre, pointing [angle] degrees clockwise from up. */
    private fun drawArrow(canvas: Canvas, cx: Float, cy: Float, angle: Float, distance: Float, height: Float, a: Int, fallback: String?) {
        val arrow = gameStyle?.arrow
        if (arrow == null) {
            if (fallback == null) return
            val rad = Math.toRadians(angle.toDouble())
            val x = cx + distance * kotlin.math.sin(rad).toFloat()
            val y = cy - distance * kotlin.math.cos(rad).toFloat()
            textPaint.alpha = a
            canvas.drawText(fallback, x, y - (textPaint.descent() + textPaint.ascent()) / 2f, textPaint)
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

        when (action) {
            MotionEvent.ACTION_DOWN, MotionEvent.ACTION_POINTER_DOWN -> {
                val x = event.getX(idx)
                val y = event.getY(idx)
                val hitBtn = activeButtons().firstOrNull { hits(it, x, y) }
                if (hitBtn != null) {
                    if (hitBtn.isSettings) {
                        performClick()
                    } else {
                        hitBtn.pressed = true
                        buttonPointers[pid] = hitBtn
                        ControlsNative.setKey(hitBtn.dik, hitBtn.vk, true, hitBtn.ch)
                        syncPressed()
                    }
                    return true
                }
                val stickMaxX = if (isPortraitCompact()) width * 0.56f else width * 0.45f
                val stickMinY = if (isPortraitCompact()) height * 0.72f else height * 0.25f
                if (controlMode != ControlMode.MENU && stickPointerId == -1 && x < stickMaxX && y > stickMinY) {
                    stickPointerId = pid
                    lastStickTouchX = x
                    lastStickTouchY = y
                    updateStick(x, y)
                    syncKnob()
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
                        syncKnob() // only the knob moved: the overlay itself is not redrawn
                    }
                }
            }

            MotionEvent.ACTION_UP, MotionEvent.ACTION_POINTER_UP, MotionEvent.ACTION_CANCEL -> {
                if (pid == stickPointerId || action == MotionEvent.ACTION_CANCEL) {
                    releaseStick()
                }
                val btn = buttonPointers[pid]
                if (btn != null) {
                    buttonPointers[pid] = null
                    btn.pressed = false
                    ControlsNative.setKey(btn.dik, btn.vk, false, btn.ch)
                    syncPressed()
                }
                if (action == MotionEvent.ACTION_CANCEL) {
                    releaseAll()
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
        ControlsNative.setStick(0f, 0f, false)
        syncKnob()
    }

    private fun setThrottle(up: Boolean, down: Boolean) {
        if (up != dirUp) {
            dirUp = up
            ControlsNative.setKey(InputMapper.DIK_UP, 0x26, up, 0)
        }
        if (down != dirDown) {
            dirDown = down
            ControlsNative.setKey(InputMapper.DIK_DOWN, 0x28, down, 0)
        }
    }

    fun releaseAll() {
        releaseStick()
        for (pid in buttonPointers.indices) {
            val b = buttonPointers[pid] ?: continue
            buttonPointers[pid] = null
            b.pressed = false
            ControlsNative.setKey(b.dik, b.vk, false, b.ch)
        }
        syncPressed()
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
                    ControlsNative.setStick(nx, ny, true)
                }
            } else {
                knobX = stickCx
                knobY = stickCy
                setSteer(false, false)
                setThrottle(false, false)
                ControlsNative.setStick(0f, 0f, false)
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
            ControlsNative.setKey(InputMapper.DIK_LEFT, 0x25, left, 0)
        }
        if (right != dirRight) {
            dirRight = right
            ControlsNative.setKey(InputMapper.DIK_RIGHT, 0x27, right, 0)
        }
    }
}

private const val PANEL_PAD_UNITS = 0.55f

// MotionEvent pointer ids run 0..31 (frameworks/native's MAX_POINTER_ID).
private const val MAX_POINTERS = 32

// How far a button's outline reaches past its box (bevel strokes are 3 px wide, centred on the edge).
private const val BUTTON_OUTLINE_PX = 2f

/** Where a menu D-pad button's arrow points, in degrees clockwise from up. */
private enum class ArrowDirection(val degrees: Float) { UP(0f), RIGHT(90f), DOWN(180f), LEFT(270f) }

private const val PANEL_SATURATION = 0.4f
private const val PANEL_BRIGHTNESS = 0.75f
// Left to right along the compact layout's utility strip.
private val COMPACT_STRIP_ORDER = listOf("esc", "pause", "cfg", "horn", "wprev", "wnext")
private val COMPACT_STRIP_IDS = COMPACT_STRIP_ORDER.toSet()
private val COMPACT_THUMB_IDS = setOf("fire", "car", "jump")
