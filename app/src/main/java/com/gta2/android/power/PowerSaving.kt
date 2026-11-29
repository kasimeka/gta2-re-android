package com.gta2.android.power

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.PowerManager
import androidx.core.content.ContextCompat
import com.gta2.android.rendering.FrameCap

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
    /** Ask the display for its slowest smooth rate (60 Hz) instead of its fastest. */
    val slowDisplay: Boolean,
    val interpolation: Boolean,
    val dynamicLighting: Boolean,
)

object PowerSaving {
    private val full = PowerBudget(FrameCap.Uncapped, slowDisplay = false, interpolation = true, dynamicLighting = true)
    private val frugal = PowerBudget(FrameCap.Fps(30), slowDisplay = true, interpolation = false, dynamicLighting = false)

    fun isFrugal(mode: PowerSavingMode, batterySaverOn: Boolean): Boolean = when (mode) {
        PowerSavingMode.OFF -> false
        PowerSavingMode.WITH_BATTERY_SAVER -> batterySaverOn
        PowerSavingMode.ALWAYS -> true
    }

    /** What may run: the frugal budget, or everything (each still subject to its own setting). */
    fun budget(frugalMode: Boolean): PowerBudget = if (frugalMode) frugal else full

    fun batterySaverOn(context: Context): Boolean =
        context.getSystemService(PowerManager::class.java)?.isPowerSaveMode == true

    /** Calls [onChange] whenever Android's battery saver is switched on or off. */
    fun track(context: Context, onChange: () -> Unit) {
        val receiver = object : BroadcastReceiver() {
            override fun onReceive(context: Context, intent: Intent) = onChange()
        }
        ContextCompat.registerReceiver(
            context,
            receiver,
            IntentFilter(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED),
            ContextCompat.RECEIVER_NOT_EXPORTED
        )
    }
}
