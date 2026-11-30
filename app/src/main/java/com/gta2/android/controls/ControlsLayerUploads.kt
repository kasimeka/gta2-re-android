package com.gta2.android.controls

import android.graphics.Bitmap
import com.gta2.android.common.Box
import com.gta2.android.dualscreen.DualScreen
import java.nio.ByteBuffer
import java.util.concurrent.atomic.AtomicInteger

/**
 * The controls' look on its way to the renderer, which takes it on the game's thread. Two uploads take turns, each with
 * its own direct buffers and its own task, so publishing allocates nothing once the buffers fit the surface, and the
 * game's thread never reads an upload while the UI thread fills it.
 */
internal class ControlsLayerUploads(
    /** Runs on the game's thread when an upload frees up after [claim] found none free: publish again from there. */
    private val onFreedAfterRefusal: Runnable
) {
    private val uploads = Array(UPLOADS) { LayerUpload() }

    // Uploads sent and not yet taken by the game's thread (IN_FLIGHT bits), and REFUSED once [claim] found none free.
    private val state = AtomicInteger(0)

    // UI thread: the upload after the last one sent. Tasks run in order, so the one before it is the only one that
    // can still be in flight while fewer than UPLOADS are.
    private var next = 0

    /** UI thread: the upload to fill and [send], or null while every upload is in flight. */
    fun claim(): LayerUpload? {
        // The game's thread only takes uploads, so each lost exchange is one taken: UPLOADS + 1 tries always settle.
        repeat(UPLOADS + 1) {
            val s = state.get()
            val free = (s and IN_FLIGHT) < UPLOADS
            if (state.compareAndSet(s, if (free) s + 1 else s or REFUSED)) {
                return if (free) uploads[next] else null
            }
        }
        error("controls layer upload state changed more often than $UPLOADS uploads allow")
    }

    /** UI thread: hands [upload], claimed and filled, to the game's thread through [toGameThread]. */
    fun send(upload: LayerUpload, toGameThread: (Runnable) -> Unit) {
        check(upload === uploads[next]) { "controls layer uploads go out in the order they were claimed" }
        next = (next + 1) % UPLOADS
        toGameThread(upload)
    }

    // Game thread, as an upload's task ends. Not private: the uploads call it, and lint refuses synthetic accessors.
    fun taken() {
        val before = state.getAndUpdate { (it and IN_FLIGHT) - 1 }
        check(before and IN_FLIGHT > 0) { "a controls layer upload ran that was never sent" }
        if (before and REFUSED != 0) onFreedAfterRefusal.run()
    }

    /** One look for the renderer; its task (run on the game's thread) hands it over. */
    inner class LayerUpload : Runnable {
        /** Where the pressed look goes; fill it before [keepPressed]. */
        val region = PressedRegion()
        private var released: ByteBuffer? = null
        private var pressed: ByteBuffer? = null
        private var width = 0
        private var height = 0

        // [region] while it holds the pressed look; null while no buttons show.
        private var shownRegion: PressedRegion? = null
        private var pressedMask = 0

        private val hudPanels = HudPanels()

        // [hudPanels] when the look was laid out for new dual-screen HUD quadrants; null leaves the renderer's as they
        // are.
        private var relaidHudPanels: HudPanels? = null

        /** The look with every button released, over the whole surface. */
        fun keepReleased(look: Bitmap) {
            released = copied(released, look)
            width = look.width
            height = look.height
        }

        /** The look with every button pressed, the size of [region]; [mask] has bit i set while button i is held. */
        fun keepPressed(look: Bitmap, mask: Int) {
            check(look.width == region.width && look.height == region.height) {
                "pressed look not the size of its region"
            }
            pressed = copied(pressed, look)
            shownRegion = region
            pressedMask = mask
        }

        fun keepNoPressed() {
            shownRegion = null
        }

        /** The dual-screen HUD quadrants this look was laid out for, handed to the renderer with it. */
        fun keepHudPanels(left: Box, right: Box) {
            hudPanels.left.set(left)
            hudPanels.right.set(right)
            relaidHudPanels = hudPanels
        }

        fun keepHudPanelsAsSent() {
            relaidHudPanels = null
        }

        /** [look]'s pixels, in [kept] when it is big enough, else in a new direct buffer. */
        private fun copied(kept: ByteBuffer?, look: Bitmap): ByteBuffer {
            val bytes = look.byteCount
            val buffer = if (kept != null && kept.capacity() >= bytes) kept else ByteBuffer.allocateDirect(bytes)
            buffer.clear()
            look.copyPixelsToBuffer(buffer)
            buffer.rewind()
            return buffer
        }

        override fun run() {
            relaidHudPanels?.let { DualScreen.setHudPanels(it.left, it.right) }
            ControlsNative.setControlsLayer(checkNotNull(released), width, height)
            val r = shownRegion
            if (r == null) {
                ControlsNative.clearControlsPressedLayer()
            } else {
                ControlsNative.setControlsPressedLayer(
                    checkNotNull(pressed),
                    r.left,
                    r.top,
                    r.width,
                    r.height,
                    r.boxes,
                    r.count,
                    pressedMask,
                )
            }
            taken()
        }
    }
}

private class HudPanels {
    val left = Box()
    val right = Box()
}

private const val UPLOADS = 2
private const val IN_FLIGHT = 0b011
private const val REFUSED = 0b100
