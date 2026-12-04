package com.gta2.android.port.game

import android.os.Looper
import java.util.concurrent.atomic.AtomicInteger

/**
 * The game's own thread (src/android/port/game/game_thread.cpp): the engine, its GL context and every call into the
 * game run there. The UI thread hands it calls with [post]; it runs them between refreshes, in order.
 */
internal object GameThread {
    // Single producer (the UI thread), single consumer (the game's thread). Power of two, so indices wrap with a mask.
    private const val MAX_PENDING_TASKS = 256

    private val tasks = arrayOfNulls<Runnable>(MAX_PENDING_TASKS)

    // Counts of tasks ever posted and taken; a slot's index is the count masked. Release/acquire orders the slots.
    private val posted = AtomicInteger(0)
    private val taken = AtomicInteger(0)

    init {
        check(MAX_PENDING_TASKS.countOneBits() == 1) { "MAX_PENDING_TASKS must be a power of two" }
    }

    /** UI thread. */
    fun post(task: Runnable) {
        check(Looper.getMainLooper().isCurrentThread) { "GameThread.post off the UI thread" }
        val at = posted.get()
        check(at - taken.get() < MAX_PENDING_TASKS) {
            "more than $MAX_PENDING_TASKS calls waiting for the game's thread"
        }
        tasks[at and (MAX_PENDING_TASKS - 1)] = task
        posted.set(at + 1)
        GameNative.wakeForTasks()
    }

    /** On the game's thread (GameNative.runTasks): everything posted so far. */
    fun runPending() {
        val end = posted.get()
        var at = taken.get()
        while (at != end) {
            val slot = at and (MAX_PENDING_TASKS - 1)
            val task = checkNotNull(tasks[slot])
            tasks[slot] = null
            at += 1
            taken.set(at)
            task.run()
        }
    }
}
