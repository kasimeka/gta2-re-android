package com.gta2.android.mods.lighting

import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.CodecsFor
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.ModRows
import com.gta2.android.port.settings.ModSlice
import com.gta2.android.port.settings.PropertyCodec
import com.gta2.android.port.settings.TimeOfDay

/**
 * Dynamic lighting's setting, its row on the Mods tab, and its use: lit only while the power budget allows, with the
 * day/night cycle when the time of day is the cycle (the Mods tab offers it only in builds with this slice).
 */
internal object LightingMod : ModSlice<Boolean> {
    override val default = false
    override val codecs: List<PropertyCodec<Boolean, *>> =
        with(CodecsFor<Boolean>()) { listOf(bool("fancyLighting", { it }, { _, v -> v })) }

    override fun addRows(rows: ModRows, settings: Boolean, edit: ((Boolean) -> Boolean) -> Unit) {
        rows.addSwitch(
            "Dynamic lighting",
            "Headlights, brake lights, gunfire, fires and explosions light up their surroundings",
            settings,
        ) { on ->
            edit { on }
        }
    }

    override fun apply(settings: Boolean, game: GameSettings, budget: PowerBudget) {
        Lighting.setFancyLighting(settings && budget.dynamicLighting)
        Lighting.setDayNightCycle(game.timeOfDay == TimeOfDay.CYCLE)
    }
}
