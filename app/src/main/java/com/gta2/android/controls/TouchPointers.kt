package com.gta2.android.controls

// MotionEvent pointer ids run 0..31 (frameworks/native's MAX_POINTER_ID), which also fits in one 32-bit mask.
internal const val MAX_POINTERS = 32

/** How releasing a pointer affects the touch stick. */
internal enum class StickRelease {
    /** The pointer was not on the stick, or another pointer stays in control of it. */
    NONE,

    /** The active stick pointer lifted, and an earlier stick pointer took over. */
    HANDED_OFF,

    /** The last stick pointer lifted. */
    RELEASED,
}

/**
 * Tracks which pointers hold which buttons and the stick, with zero allocation on touches.
 *
 * Multiple pointers can hold the same button (it presses on the first and releases on the last) or the stick (the
 * newest pointer steers, and lifting it hands back to the previous one without releasing).
 */
internal class TouchPointers {
    init {
        check(MAX_POINTERS <= Int.SIZE_BITS) { "$MAX_POINTERS pointers do not fit in a ${Int.SIZE_BITS}-bit mask" }
    }

    // Which button each pointer holds, indexed by pointer id.
    private val buttonByPointer = arrayOfNulls<ButtonId>(MAX_POINTERS)

    // Bitmask of pointer ids holding each button, indexed by ButtonId.ordinal.
    private val holdersByButton = IntArray(ButtonId.entries.size)

    // Pointers holding the stick in press order; stickOrder[stickCount - 1] is the active one.
    private val stickOrder = IntArray(MAX_POINTERS)
    private var stickCount = 0
    private var stickMask = 0
    private val stickX = FloatArray(MAX_POINTERS)
    private val stickY = FloatArray(MAX_POINTERS)

    /** Buttons currently held by at least one pointer. */
    var held: HeldButtons = HeldButtons.NONE
        private set

    val hasStick: Boolean
        get() = stickCount > 0

    fun isTracked(pid: Int): Boolean {
        checkPointer(pid)
        return buttonByPointer[pid] != null || (stickMask and (1 shl pid)) != 0
    }

    /** Position of the active stick pointer; only valid while [hasStick]. */
    fun stickAt(): Point {
        check(stickCount > 0) { "no pointer holds the stick" }
        val active = stickOrder[stickCount - 1]
        return Point(stickX[active], stickY[active])
    }

    /** Records [pid] holding [id]; true only when [id] was not already held by another pointer. */
    fun pressButton(pid: Int, id: ButtonId): Boolean {
        checkPointer(pid)
        check(!isTracked(pid)) { "pointer $pid is already tracked" }
        val prev = holdersByButton[id.ordinal]
        holdersByButton[id.ordinal] = prev or (1 shl pid)
        buttonByPointer[pid] = id
        held += id
        return prev == 0
    }

    /** Releases [pid] from its button; returns that button only when it was the last pointer holding it. */
    fun releaseButton(pid: Int): ButtonId? {
        checkPointer(pid)
        val id = buttonByPointer[pid] ?: return null
        buttonByPointer[pid] = null
        val remaining = holdersByButton[id.ordinal] and (1 shl pid).inv()
        holdersByButton[id.ordinal] = remaining
        if (remaining != 0) return null
        held -= id
        return id
    }

    /** Adds [pid] as the active stick pointer at [at]. */
    fun pressStick(pid: Int, at: Point) {
        checkPointer(pid)
        check(!isTracked(pid)) { "pointer $pid is already tracked" }
        check(stickCount < MAX_POINTERS) { "stick stack full ($MAX_POINTERS pointers)" }
        stickOrder[stickCount] = pid
        stickCount++
        stickMask = stickMask or (1 shl pid)
        stickX[pid] = at.x
        stickY[pid] = at.y
    }

    /** Updates [pid]'s position if it holds the stick; true only when the active stick pointer moved. */
    fun moveStick(pid: Int, at: Point): Boolean {
        checkPointer(pid)
        if ((stickMask and (1 shl pid)) == 0) return false
        val moved = stickX[pid] != at.x || stickY[pid] != at.y
        stickX[pid] = at.x
        stickY[pid] = at.y
        return moved && stickCount > 0 && stickOrder[stickCount - 1] == pid
    }

    /** Releases [pid] from the stick if it held it. */
    fun releaseStickPointer(pid: Int): StickRelease {
        checkPointer(pid)
        val bit = 1 shl pid
        if ((stickMask and bit) == 0) return StickRelease.NONE
        stickMask = stickMask and bit.inv()
        val wasActive = stickOrder[stickCount - 1] == pid
        val index = indexOfStickPointer(pid)
        check(index >= 0) { "stick pointer $pid in mask but missing from stack" }
        stickCount--
        for (i in index until stickCount) {
            stickOrder[i] = stickOrder[i + 1]
        }
        return when {
            stickCount == 0 -> StickRelease.RELEASED
            wasActive -> StickRelease.HANDED_OFF
            else -> StickRelease.NONE
        }
    }

    fun clearStick() {
        stickCount = 0
        stickMask = 0
    }

    /** Clears every button pointer and returns the buttons that were held. */
    fun clearButtons(): HeldButtons {
        val previouslyHeld = held
        buttonByPointer.fill(null)
        holdersByButton.fill(0)
        held = HeldButtons.NONE
        return previouslyHeld
    }

    private fun indexOfStickPointer(pid: Int): Int {
        for (i in 0 until stickCount) {
            if (stickOrder[i] == pid) return i
        }
        return NOT_FOUND
    }

    private fun checkPointer(pid: Int) {
        check(pid in 0 until MAX_POINTERS) { "pointer id $pid, the overlay tracks 0 until $MAX_POINTERS" }
    }
}

private const val NOT_FOUND = -1
