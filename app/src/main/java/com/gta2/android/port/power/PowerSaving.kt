package com.gta2.android.port.power

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.PowerManager
import androidx.core.content.ContextCompat
import com.gta2.android.port.rendering.FrameCap

/** When the game runs frugally: never, while Android's battery saver is on, or always. */
enum class PowerSavingMode(val id: Int) {
    OFF(0),
    WITH_BATTERY_SAVER(1),
    ALWAYS(2);

    companion object {
        fun fromId(id: Int): PowerSavingMode? = entries.firstOrNull { it.id == id }
    }
}

/**
 * The frugal mode's choices, as data: what it turns down to save battery. Drawing is the cost: the game's logic only
 * steps 30 times a second, so frames beyond that are interpolation, and per-pixel lighting is the heaviest shader work.
 */
data class PowerBudget(
    /** How often frames may be drawn. */
    val frameCap: FrameCap,
    val interpolation: Boolean,
    val dynamicLighting: Boolean,
) {
    companion object {
        /** Everything may run (each still subject to its own setting). */
        val FULL = PowerBudget(FrameCap.Uncapped, interpolation = true, dynamicLighting = true)
        val FRUGAL = PowerBudget(FrameCap.Fps(30), interpolation = false, dynamicLighting = false)
    }
}

/** Android's battery saver. */
enum class BatterySaver {
    ON,
    OFF,
}

object PowerSaving {
    /** What may run in [mode] while the battery saver is [batterySaver]. */
    fun budgetFor(mode: PowerSavingMode, batterySaver: BatterySaver): PowerBudget =
        when (mode) {
            PowerSavingMode.OFF -> PowerBudget.FULL
            PowerSavingMode.WITH_BATTERY_SAVER ->
                when (batterySaver) {
                    BatterySaver.ON -> PowerBudget.FRUGAL
                    BatterySaver.OFF -> PowerBudget.FULL
                }
            PowerSavingMode.ALWAYS -> PowerBudget.FRUGAL
        }

    fun batterySaver(context: Context): BatterySaver =
        if (context.getSystemService(PowerManager::class.java)?.isPowerSaveMode == true) BatterySaver.ON
        else BatterySaver.OFF

    /** Calls [onChange] whenever Android's battery saver is switched on or off, until the returned handle is closed. */
    fun track(context: Context, onChange: () -> Unit): AutoCloseable {
        val receiver =
            object : BroadcastReceiver() {
                override fun onReceive(context: Context, intent: Intent) = onChange()
            }
        ContextCompat.registerReceiver(
            context,
            receiver,
            IntentFilter(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED),
            ContextCompat.RECEIVER_NOT_EXPORTED,
        )
        return AutoCloseable { context.unregisterReceiver(receiver) }
    }
}
