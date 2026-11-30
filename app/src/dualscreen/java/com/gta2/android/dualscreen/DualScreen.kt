package com.gta2.android.dualscreen

import android.view.View
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat
import com.gta2.android.common.Box
import com.gta2.android.common.NativeLibrary
import kotlin.math.max
import kotlin.math.min

/**
 * The dual-screen slice's facade: portrait panels under the world view, laid out here and drawn by
 * port/dualscreen.
 */
internal object DualScreen {
    /** Called on the game's thread when the HUD's extent changed by a pixel or more. */
    @Volatile var hudContentListener: HudContentListener? = null

    /** Game thread. */
    fun setEnabled(on: Boolean) = DualScreenNative.setEnabled(on)

    /** Game thread. */
    fun setViewportHudScale(scale: Float) = DualScreenNative.setViewportHudScale(scale)

    /** The HUD quadrants the panels were laid out with. Game thread. */
    fun setHudPanels(left: Box, right: Box) =
        DualScreenNative.setPanels(
            left.left,
            left.top,
            left.right,
            left.bottom,
            right.left,
            right.top,
            right.right,
            right.bottom,
        )

    // Fills the caller's preallocated panels in place, so a layout allocates nothing; its inputs
    // stay flat.
    @Suppress("LongParameterList")
    fun layOutClassic(
        w: Float,
        h: Float,
        pad: Float,
        stick: Box,
        buttons: Box,
        hud: HudContent,
        out: DualScreenPanels,
    ) = DualScreenLayout.classic(w, h, pad, stick, buttons, hud, out)

    // Fills the caller's preallocated panels in place, so a layout allocates nothing; its inputs
    // stay flat.
    @Suppress("LongParameterList")
    fun layOutCompact(
        w: Float,
        h: Float,
        pad: Float,
        stripContent: Float,
        thumbs: Box,
        hud: HudContent,
        out: DualScreenPanels,
    ) = DualScreenLayout.compact(w, h, pad, stripContent, thumbs, hud, out)

    /**
     * Keeps top-anchored viewport HUD (zone names) below the status bar and camera cutout, which
     * stay where they are even while the bars are hidden. Follows [root]'s insets; [onGameThread]
     * hands each update to the game's thread.
     */
    fun trackTopInset(root: View, onGameThread: (Runnable) -> Unit) {
        ViewCompat.setOnApplyWindowInsetsListener(root) { _, insets ->
            val px = topInsetOf(insets)
            onGameThread { DualScreenNative.setTopInset(px) }
            insets
        }
    }

    private fun topInsetOf(insets: WindowInsetsCompat): Float =
        insets
            .getInsetsIgnoringVisibility(
                WindowInsetsCompat.Type.statusBars() or WindowInsetsCompat.Type.displayCutout()
            )
            .top
            .toFloat()
}

/**
 * Bound by port/dualscreen/dualscreen_jni.cpp; the setters run on the game's thread, which reads
 * them while drawing.
 */
private object DualScreenNative {
    init {
        NativeLibrary.load()
    }

    external fun setEnabled(on: Boolean)

    @Suppress("LongParameterList") // JNI: two boxes as plain floats
    external fun setPanels(
        leftL: Float,
        leftT: Float,
        leftR: Float,
        leftB: Float,
        rightL: Float,
        rightT: Float,
        rightR: Float,
        rightB: Float,
    )

    external fun setViewportHudScale(scale: Float)

    /** Status bar and display cutout height at the top of the screen, in pixels. */
    external fun setTopInset(px: Float)

    /**
     * Lowest HUD pixel left and right of the quadrant split, in view pixels; negative when nothing
     * is drawn there.
     */
    @JvmStatic
    fun onHudContentChanged(left: Float, right: Float) {
        DualScreen.hudContentListener?.onHudContentChanged(
            HudContent(HudBottom.fromNative(left), HudBottom.fromNative(right))
        )
    }
}

/**
 * Panels tile the band under the world view with no gaps; neighbouring bevels touch. The band is as
 * tall as its tallest column's content (so it follows the controls' scale and the HUD), at most
 * [MAX_BAND_FRAC] of the screen; the world view takes the rest. Each column is shared in proportion
 * to what its sheets hold, so spare space spreads evenly instead of pooling in one sheet.
 */
private object DualScreenLayout {
    private const val MAX_BAND_FRAC = 0.50f
    private const val HUD_SPLIT = 0.42f
    private const val MIN_SPLIT = 0.30f
    private const val MAX_SPLIT = 0.60f
    private const val MIN_HUD_FRAC = 0.08f
    private const val UNKNOWN_HUD_FRAC = 0.12f

    /**
     * Two columns: HUD quadrant over the stick panel on the left, over the buttons panel on the
     * right.
     */
    // Fills the caller's preallocated panels in place, so a layout allocates nothing; its inputs
    // stay flat.
    @Suppress("LongParameterList")
    fun classic(
        w: Float,
        h: Float,
        pad: Float,
        stick: Box,
        buttons: Box,
        hud: HudContent,
        out: DualScreenPanels,
    ) {
        val split = ((stick.right + buttons.left) / 2f).coerceIn(w * MIN_SPLIT, w * MAX_SPLIT)
        val leftHud = hudHeight(hud.left, h) + pad
        val rightHud = hudHeight(hud.right, h) + pad
        val leftControls = h - (stick.top - pad)
        val rightControls = h - (buttons.top - pad)
        val top = bandTop(h, max(leftHud + leftControls, rightHud + rightControls))
        val leftBottom = top + firstShare(h - top, leftHud, leftControls, h)
        val rightBottom = top + firstShare(h - top, rightHud, rightControls, h)
        out.hudLeft.set(0f, top, split, leftBottom)
        out.hudRight.set(split, top, w, rightBottom)
        out.firstSheet.set(0f, leftBottom, split, h)
        out.firstSheetStyle = PanelStyle.STICK
        out.buttonsSheet.set(split, rightBottom, w, h)
    }

    /**
     * HUD quadrants, then the utility strip, then the thumb panel, stacked down to the screen
     * bottom.
     */
    // Fills the caller's preallocated panels in place, so a layout allocates nothing; its inputs
    // stay flat.
    @Suppress("LongParameterList")
    fun compact(
        w: Float,
        h: Float,
        pad: Float,
        stripContent: Float,
        thumbs: Box,
        hud: HudContent,
        out: DualScreenPanels,
    ) {
        val hudSheet = hudHeight(hud.left.lowest(hud.right), h) + pad
        val stripSheet = stripContent + 2f * pad
        val thumbsSheet = h - (thumbs.top - pad)
        val top = bandTop(h, hudSheet + stripSheet + thumbsSheet)
        val span = h - top
        val hudBottom = top + firstShare(span, hudSheet, stripSheet + thumbsSheet, h)
        val thumbsTop =
            hudBottom + laterShare(span, stripSheet, hudSheet + stripSheet + thumbsSheet)
        val split = w * HUD_SPLIT
        out.hudLeft.set(0f, top, split, hudBottom)
        out.hudRight.set(split, top, w, hudBottom)
        out.firstSheet.set(0f, hudBottom, w, thumbsTop)
        out.firstSheetStyle = PanelStyle.STRIP
        out.buttonsSheet.set(0f, thumbsTop, w, h)
    }

    /** Where a band holding [content] starts, from the bottom of a screen [h] tall. */
    private fun bandTop(h: Float, content: Float): Float = h - min(content, h * MAX_BAND_FRAC)

    private fun hudHeight(contentBottom: HudBottom, h: Float): Float =
        contentBottom.fold({ h * UNKNOWN_HUD_FRAC }) { max(it, h * MIN_HUD_FRAC) }

    /**
     * Height of the first (HUD) sheet atop sheets holding [rest] in a column of height [span].
     * Spare space is shared in proportion to each sheet's content; if the content doesn't fit, the
     * HUD sheet gives way.
     */
    private fun firstShare(span: Float, first: Float, rest: Float, h: Float): Float {
        val total = first + rest
        return if (total <= span) first * span / total else max(span - rest, h * MIN_HUD_FRAC)
    }

    /**
     * Height of a sheet below the HUD's holding [content], in a column of height [span] whose
     * sheets hold [total].
     */
    private fun laterShare(span: Float, content: Float, total: Float): Float =
        if (total <= span) content * span / total else content
}
