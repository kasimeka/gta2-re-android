package com.gta2.android.rendering

import java.util.concurrent.locks.LockSupport

/**
 * Caps how often frames are drawn (the power-saving budget): before each frame on the GL thread it waits until the
 * next one is due. Uncapped (0) it returns at once and frames follow the display's refresh.
 */
internal class FramePacer {
    @Volatile
    var maxFps: Int = 0

    private var nextFrameNs = 0L

    fun waitForNextFrame() {
        val fps = maxFps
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
