package com.gta2.android.mods.spawndistance

import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.CodecsFor
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.ModRows
import com.gta2.android.port.settings.ModSlice
import com.gta2.android.port.settings.PropertyCodec
import com.gta2.android.port.settings.Slider

private const val PERCENT = 100f
private val DISTANCE = 50..200

/** The spawn distance (a percentage of the original), its row on the Mods tab, and its use. */
internal object SpawnDistanceMod : ModSlice<Int> {
    override val default = 100
    override val codecs: List<PropertyCodec<Int, *>> =
        with(CodecsFor<Int>()) { listOf(int("spawnDistance", { it }, { _, v -> v })) }

    override fun normalised(settings: Int) = settings.coerceIn(DISTANCE)

    override fun addRows(rows: ModRows, settings: Int, edit: ((Int) -> Int) -> Unit) {
        rows.addSlider(
            Slider(
                "Spawn distance",
                "Where cars and people appear and disappear: 100% is just off screen, as in the original; below that, on screen",
                "%",
                DISTANCE,
            ),
            settings,
        ) { distance ->
            edit { distance }
        }
    }

    override fun apply(settings: Int, game: GameSettings, budget: PowerBudget) =
        SpawnDistance.setMultiple(settings / PERCENT)
}
