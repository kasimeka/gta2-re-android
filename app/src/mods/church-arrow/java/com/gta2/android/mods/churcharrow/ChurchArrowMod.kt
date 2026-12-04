package com.gta2.android.mods.churcharrow

import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.CodecsFor
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.ModRows
import com.gta2.android.port.settings.ModSlice
import com.gta2.android.port.settings.PropertyCodec

/** The church arrow's setting, its row on the Mods tab (greyed out while the game's arrows are hidden), and its use. */
internal object ChurchArrowMod : ModSlice<ChurchArrowMode> {
    override val default = ChurchArrowMode.HIDDEN
    override val codecs: List<PropertyCodec<ChurchArrowMode, *>> =
        with(CodecsFor<ChurchArrowMode>()) {
            listOf(bool("churchArrow", { it == ChurchArrowMode.SHOWN }, { _, v -> ChurchArrowMode.of(shown = v) }))
        }
    override val needsHudArrows = true

    override fun addRows(
        rows: ModRows,
        settings: ChurchArrowMode,
        edit: ((ChurchArrowMode) -> ChurchArrowMode) -> Unit,
    ) {
        rows.addSwitch(
            "Church arrow",
            "An extra arrow pointing at the district's church, where you save the game",
            settings == ChurchArrowMode.SHOWN,
        ) { shown ->
            edit { ChurchArrowMode.of(shown) }
        }
    }

    override fun apply(settings: ChurchArrowMode, game: GameSettings, budget: PowerBudget) =
        ChurchArrow.setChurchArrow(settings)
}
