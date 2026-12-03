// A stub keeps the slice's contract and ignores what it is given.
@file:Suppress("UnusedParameter")

package com.gta2.android.mods.churcharrow

/** Built instead of the church arrow slice when it is compiled out (`-Pgta2.churchArrow=false`): no arrow. */
internal object ChurchArrow {
    fun setChurchArrow(mode: ChurchArrowMode) = Unit
}
