// A stub keeps the slice's contract and ignores what it is given.
@file:Suppress("UnusedParameter")

package com.gta2.android.mods.radar.map

import com.gta2.android.port.controls.SpareTouches

/** Built instead of the pause map when the radar is compiled out (`-Pgta2.radar=false`): no map, no touches taken. */
internal object PauseMap {
    // The stub answers the real slice's call with what it would give when the map never shows.
    @Suppress("FunctionOnlyReturningConstant") fun touches(tapSlopPx: Float): SpareTouches? = null
}
