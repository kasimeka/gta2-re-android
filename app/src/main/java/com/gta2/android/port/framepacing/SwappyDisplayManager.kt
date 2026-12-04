package com.gta2.android.port.framepacing

import android.app.Activity
import android.hardware.display.DisplayManager
import android.os.Handler
import android.os.HandlerThread
import android.view.Display

/**
 * Swappy's display listener (src/third_party/swappy, SwappyDisplayManager.cpp), which it uses on Android 9 to 11, where
 * the NDK cannot report refresh-rate changes. Swappy builds it, calls it and binds its natives through JNI, by these
 * names and signatures.
 */
internal class SwappyDisplayManager(private val cookie: Long, private val activity: Activity) :
    DisplayManager.DisplayListener {
    private val displayManager = activity.getSystemService(DisplayManager::class.java)
    private val thread = HandlerThread("SwappyDisplay").apply { start() }
    // Read and written only on [thread] once the listener is registered.
    private var current: Display.Mode

    init {
        val display = defaultDisplay()
        current = display.mode
        sendModes(display)
        displayManager.registerDisplayListener(this, Handler(thread.looper))
    }

    /** Called from native code. */
    fun setPreferredDisplayModeId(modeId: Int) {
        activity.runOnUiThread {
            val window = activity.window
            window.attributes = window.attributes.apply { preferredDisplayModeId = modeId }
        }
    }

    /** Called from native code. */
    fun terminate() {
        displayManager.unregisterDisplayListener(this)
        thread.quit()
    }

    override fun onDisplayAdded(displayId: Int) = Unit

    override fun onDisplayRemoved(displayId: Int) = Unit

    override fun onDisplayChanged(displayId: Int) {
        val display = defaultDisplay()
        val mode = display.mode
        val resized = !sameResolution(mode, current)
        val refreshRate = display.refreshRate
        val rateChanged = refreshRate != current.refreshRate
        current = mode
        if (resized) sendModes(display)
        if (rateChanged) {
            val periodNs = periodNsOf(refreshRate)
            val sfOffsetNs = periodNs - (display.presentationDeadlineNanos - NANOS_PER_MS)
            nOnRefreshPeriodChanged(cookie, periodNs, display.appVsyncOffsetNanos, sfOffsetNs)
        }
    }

    private fun defaultDisplay(): Display =
        checkNotNull(displayManager.getDisplay(Display.DEFAULT_DISPLAY)) { "no default display" }

    private fun sendModes(display: Display) {
        val modes = refreshModesAt(display.mode, display.supportedModes)
        nSetSupportedRefreshPeriods(cookie, modes.periodsNs, modes.modeIds)
    }

    private external fun nSetSupportedRefreshPeriods(cookie: Long, refreshPeriods: LongArray, modeIds: IntArray)

    private external fun nOnRefreshPeriodChanged(cookie: Long, refreshPeriod: Long, appOffset: Long, sfOffset: Long)
}

/** Refresh periods in nanoseconds beside the display mode ids they come from, as Swappy takes them. */
internal class RefreshModes(val periodsNs: LongArray, val modeIds: IntArray)

/** The modes at [current]'s resolution: the refresh rates Swappy may switch between without a resize. */
internal fun refreshModesAt(current: Display.Mode, modes: Array<Display.Mode>): RefreshModes {
    val same = modes.filter { sameResolution(it, current) }
    return RefreshModes(
        LongArray(same.size) { periodNsOf(same[it].refreshRate) },
        IntArray(same.size) { same[it].modeId },
    )
}

internal fun sameResolution(a: Display.Mode, b: Display.Mode): Boolean =
    a.physicalWidth == b.physicalWidth && a.physicalHeight == b.physicalHeight

internal fun periodNsOf(refreshRate: Float): Long = (NANOS_PER_SECOND / refreshRate).toLong()

private const val NANOS_PER_MS = 1_000_000L
private const val NANOS_PER_SECOND = 1_000_000_000f
