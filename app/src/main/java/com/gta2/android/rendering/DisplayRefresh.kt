package com.gta2.android.rendering

import android.app.Activity
import android.os.Build
import android.view.Display
import android.view.Surface

/**
 * Asks for the display's fastest refresh rate. Without this, Android (and vendor per-app limits) keep
 * the game at 60 Hz on 90/120 Hz screens, and frame interpolation never gets past 60 fps.
 */
internal object DisplayRefresh {
    private fun displayOf(activity: Activity): Display? =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            activity.display
        } else {
            @Suppress("DEPRECATION")
            activity.windowManager.defaultDisplay
        }

    /** The fastest mode at the current resolution, so the switch never changes the screen size. */
    private fun fastestMode(display: Display): Display.Mode? {
        val current = display.mode
        return display.supportedModes
            .filter { it.physicalWidth == current.physicalWidth && it.physicalHeight == current.physicalHeight }
            .maxByOrNull { it.refreshRate }
    }

    /** The panel's top refresh rate at the current resolution (60 when unknown). */
    fun fastestRate(activity: Activity): Float = displayOf(activity)?.let(::fastestMode)?.refreshRate ?: 60f

    fun requestFastest(activity: Activity) {
        val mode = displayOf(activity)?.let(::fastestMode) ?: return
        activity.window.attributes = activity.window.attributes.apply { preferredDisplayModeId = mode.modeId }
    }

    /** Also tells the compositor the game's own surface wants that rate (Android 11+). */
    fun requestFastest(activity: Activity, surface: Surface) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R || !surface.isValid) return
        val rate = displayOf(activity)?.let(::fastestMode)?.refreshRate ?: return
        surface.setFrameRate(rate, Surface.FRAME_RATE_COMPATIBILITY_FIXED_SOURCE)
    }
}
