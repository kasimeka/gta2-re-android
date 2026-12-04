package com.gta2.android.mods.radar.map

import android.os.SystemClock
import com.gta2.android.common.NativeLibrary
import com.gta2.android.port.controls.SpareTouches

/** The radar's pause map: the touches it takes while the game shows it. */
internal object PauseMap {
    // Set on the game's thread (PauseMapNative.onPauseMapShown), read on the UI thread.
    @Volatile internal var shown = false

    /** The fingers on the map, for the touch overlay; [tapSlopPx] is how far a tap may wander, in view pixels. */
    fun touches(tapSlopPx: Float): SpareTouches? =
        MapGestures(
            moves =
                object : MapMoves {
                    override fun pan(dx: Float, dy: Float) = PauseMapNative.panPauseMap(dx, dy)

                    override fun zoom(factor: Float, focusX: Float, focusY: Float) =
                        PauseMapNative.zoomPauseMap(factor, focusX, focusY)

                    override fun recentre() = PauseMapNative.recentrePauseMap()
                },
            shown = { shown },
            clockMs = SystemClock::uptimeMillis,
            tapSlopPx = tapSlopPx,
        )
}

/** Bound by src/android/mods/radar/map; the gestures may come from any thread. */
internal object PauseMapNative {
    init {
        NativeLibrary.load()
    }

    external fun panPauseMap(dxPixels: Float, dyPixels: Float)

    external fun zoomPauseMap(factor: Float, focusX: Float, focusY: Float)

    external fun recentrePauseMap()

    @JvmStatic
    fun onPauseMapShown(shown: Boolean) {
        PauseMap.shown = shown
    }
}
