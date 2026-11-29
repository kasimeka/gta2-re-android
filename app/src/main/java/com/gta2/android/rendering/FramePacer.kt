package com.gta2.android.rendering

import java.util.concurrent.locks.LockSupport

/** The tighter of two frame-rate caps, 0 meaning none: the power budget and what the content needs. */
internal fun cappedFps(budgetFps: Int, contentFps: Int): Int = when {
    budgetFps <= 0 -> contentFps.coerceAtLeast(0)
    contentFps <= 0 -> budgetFps
    else -> minOf(budgetFps, contentFps)
}

/**
 * Caps how often frames are drawn: before each frame on the GL thread it waits until the next one is due. The cap is
 * the power-saving budget ([maxFps]) or the content's own rate ([contentFps], e.g. the game's menus step 30 times a
 * second), whichever is lower. Uncapped (0) it returns at once and frames follow the display's refresh.
 */
internal class FramePacer {
    @Volatile
    var maxFps: Int = 0

    /** Set on the GL thread after each frame (GameNative.drawFrame); read by the UI thread for the surface rate. */
    @Volatile
    var contentFps: Int = 0
        private set

    val fps: Int get() = cappedFps(maxFps, contentFps)

    private var nextFrameNs = 0L

    /** Records the content's rate; true when it changed (the surface's frame rate should follow). */
    fun updateContentFps(fps: Int): Boolean {
        if (fps == contentFps) return false
        contentFps = fps
        return true
    }

    fun waitForNextFrame() {
        val fps = fps
        if (fps <= 0) return
        val intervalNs = 1_000_000_000L / fps
        val wait = nextFrameNs - System.nanoTime()
        if (wait > 0) {
            LockSupport.parkNanos(wait)
        }
        val now = System.nanoTime()
        // Behind by more than a frame (a slow frame, a pause): start again from now rather than rushing to catch up.
        nextFrameNs = if (now - nextFrameNs > intervalNs) now + intervalNs else nextFrameNs + intervalNs
    }
}
