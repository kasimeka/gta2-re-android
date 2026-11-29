package com.gta2.android.rendering

import android.app.Activity
import android.os.Build
import android.view.Display
import android.view.Surface

/**
 * Picks the display's refresh rate: its fastest normally (without asking, Android and vendor per-app limits keep the
 * game at 60 Hz on 90/120 Hz screens), its slowest smooth one (60 Hz) to save power.
 */
internal object DisplayRefresh {
    private const val SMOOTH_HZ = 59f

    private fun displayOf(activity: Activity): Display? =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            activity.display
        } else {
            @Suppress("DEPRECATION")
            activity.windowManager.defaultDisplay
        }

    /** Among the modes at the current resolution (a switch never changes the screen size): the fastest, or the
     *  slowest still at least 60 Hz when [slow]. */
    fun pick(modes: List<Display.Mode>, current: Display.Mode, slow: Boolean): Display.Mode? {
        val sameSize = modes.filter { it.physicalWidth == current.physicalWidth && it.physicalHeight == current.physicalHeight }
        return if (slow) {
            sameSize.filter { it.refreshRate >= SMOOTH_HZ }.minByOrNull { it.refreshRate } ?: sameSize.minByOrNull { it.refreshRate }
        } else {
            sameSize.maxByOrNull { it.refreshRate }
        }
    }

    private fun modeFor(activity: Activity, slow: Boolean): Display.Mode? =
        displayOf(activity)?.let { pick(it.supportedModes.toList(), it.mode, slow) }

    fun request(activity: Activity, slow: Boolean) {
        val mode = modeFor(activity, slow) ?: return
        activity.window.attributes = activity.window.attributes.apply { preferredDisplayModeId = mode.modeId }
    }

    /** Also tells the compositor what the game's own surface draws at (Android 11+): its cap, or the mode's rate. */
    fun request(activity: Activity, surface: Surface, slow: Boolean, cap: FrameCap) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || !surface.isValid) return
        val rate = when (cap) {
            FrameCap.Uncapped -> modeFor(activity, slow)?.refreshRate ?: return
            is FrameCap.Fps -> cap.fps.toFloat()
        }
        surface.setFrameRate(rate, Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE)
    }
}
