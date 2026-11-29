package com.gta2.android.dualscreen

import android.view.View
import androidx.core.view.ViewCompat
import androidx.core.view.WindowInsetsCompat

/**
 * Height of the status bar and camera cutout at the top of the screen. They stay where they are even
 * while the bars are hidden, so top-anchored viewport HUD (zone names) is kept just below them.
 */
internal object TopInset {
    var px = 0f
        private set

    private fun of(insets: WindowInsetsCompat): Float =
        insets.getInsetsIgnoringVisibility(WindowInsetsCompat.Type.statusBars() or WindowInsetsCompat.Type.displayCutout()).top.toFloat()

    /** Follows [root]'s insets; [onGlThread] runs the native update where the renderer reads it. */
    fun track(root: View, onGlThread: (Runnable) -> Unit) {
        ViewCompat.setOnApplyWindowInsetsListener(root) { _, insets ->
            px = of(insets)
            val latest = px
            onGlThread { DualScreenNative.setTopInset(latest) }
            insets
        }
    }
}
