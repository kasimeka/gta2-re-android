package com.gta2.android.rendering

import android.opengl.EGL14
import java.util.concurrent.locks.LockSupport

/**
 * Draws at the display's fastest rate without waiting for vsync. Vendor refresh policies (HyperOS's) measure how
 * fast an app actually draws and pick the refresh rate from that; an app that waits for vsync at 60 Hz can only ever
 * draw 60 fps, so it stays at 60. Pacing the frames here instead lets the measured rate reach the panel's top rate.
 */
internal class FramePacer(maxHz: Float) {
    private val intervalNs = (1_000_000_000.0 / maxHz.coerceIn(30f, 240f)).toLong()
    private var nextFrameNs = 0L

    /** On the GL thread, with the context current. */
    fun unlockSwapInterval() {
        EGL14.eglSwapInterval(EGL14.eglGetCurrentDisplay(), 0)
    }

    /** On the GL thread, before each frame: sleeps until the next frame is due. */
    fun waitForNextFrame() {
        val now = System.nanoTime()
        if (nextFrameNs - now > 0) {
            LockSupport.parkNanos(nextFrameNs - now)
        }
        // Behind by more than a frame (a slow frame, a pause): start again from now rather than rushing to catch up.
        val base = if (System.nanoTime() - nextFrameNs > intervalNs) System.nanoTime() else nextFrameNs
        nextFrameNs = base + intervalNs
    }
}
