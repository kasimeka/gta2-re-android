package com.gta2.android.dualscreen

import android.view.View

/** Built instead of the dual-screen slice when it is compiled out: nothing sits under the top inset. */
internal object TopInset {
    const val px = 0f

    fun track(root: View, onGameThread: (Runnable) -> Unit) = Unit
}
