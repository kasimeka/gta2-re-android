package com.gta2.android.rendering

import java.util.concurrent.locks.LockSupport

/**
 * Caps how often frames are drawn: before each frame on the GL thread it waits until the next one is due. The cap is
 * the tighter of the power-saving [budget] and what the [content] needs (the game's menus step 30 times a second).
 * Uncapped, it returns at once and frames follow the display's refresh.
 */
internal class FramePacer {
    @Volatile
    var budget: FrameCap = FrameCap.Uncapped

    /** Set on the GL thread after each frame; also read by the UI thread for the surface's frame rate. */
    @Volatile
    var content: FrameCap = FrameCap.Uncapped
        private set

    val cap: FrameCap get() = budget.tighter(content)

    private var nextFrameNs = 0L

    /** Records what the content needs; true when that changed (the surface's frame rate should follow). */
    fun updateContent(cap: FrameCap): Boolean {
        if (cap == content) return false
        content = cap
        return true
    }

    fun waitForNextFrame() {
        val intervalNs = when (val cap = cap) {
            FrameCap.Uncapped -> return
            is FrameCap.Fps -> 1_000_000_000L / cap.fps
        }
        val wait = nextFrameNs - System.nanoTime()
        if (wait > 0) {
            LockSupport.parkNanos(wait)
        }
        val now = System.nanoTime()
        // Behind by more than a frame (a slow frame, a pause): start again from now rather than rushing to catch up.
        nextFrameNs = if (now - nextFrameNs > intervalNs) now + intervalNs else nextFrameNs + intervalNs
    }
}
