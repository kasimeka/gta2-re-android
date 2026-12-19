package com.gta2.android.mods.timeofday

import com.gta2.android.R
import com.gta2.android.common.NativeLibrary
import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.Choice
import com.gta2.android.port.settings.CodecsFor
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.ModRows
import com.gta2.android.port.settings.ModSlice
import com.gta2.android.port.settings.PropertyCodec

/** The time of day, its row on the Mods tab, and how it reaches the game. */
internal object TimeOfDayMod : ModSlice<TimeOfDay> {
    override val default = TimeOfDay.CYCLE
    override val codecs: List<PropertyCodec<TimeOfDay, *>> =
        with(CodecsFor<TimeOfDay>()) { listOf(id("timeOfDay", { it }, { _, v -> v }, { it.id }, TimeOfDay::fromId)) }

    override fun addRows(rows: ModRows, settings: TimeOfDay, edit: ((TimeOfDay) -> TimeOfDay) -> Unit) {
        rows.addChoice(
            R.string.mod_time_of_day,
            listOf(
                Choice(TimeOfDay.CYCLE, R.string.mod_time_of_day_cycle, R.string.mod_time_of_day_cycle_summary),
                Choice(TimeOfDay.DUSK, R.string.mod_time_of_day_dusk, R.string.mod_time_of_day_dusk_summary),
                Choice(TimeOfDay.NOON, R.string.mod_time_of_day_noon, R.string.mod_time_of_day_noon_summary),
            ),
            settings,
        ) { time ->
            edit { time }
        }
    }

    override fun apply(settings: TimeOfDay, game: GameSettings, budget: PowerBudget) =
        TimeOfDayNative.setTimeOfDay(settings.id)
}

/** Bound by src/android/mods/time-of-day. Game thread. */
private object TimeOfDayNative {
    init {
        NativeLibrary.load()
    }

    external fun setTimeOfDay(id: Int)
}
