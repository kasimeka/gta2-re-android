package com.gta2.android.game

import java.util.concurrent.ConcurrentLinkedQueue

/**
 * The game's own thread (port/game/game_thread.cpp): the engine, its GL context and every call into the game run
 * there. Other threads hand it calls with [post]; it runs them between refreshes, in order.
 */
internal object GameThread {
    private val pending = ConcurrentLinkedQueue<Runnable>()

    fun post(task: Runnable) {
        pending.add(task)
        GameNative.wakeForTasks()
    }

    /** On the game's thread (GameNative.runTasks): everything posted so far. */
    fun runPending() {
        while (true) {
            val task = pending.poll() ?: return
            task.run()
        }
    }
}
