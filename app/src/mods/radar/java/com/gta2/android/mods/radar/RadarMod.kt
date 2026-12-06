package com.gta2.android.mods.radar

import com.gta2.android.mods.radar.map.PauseMap
import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.CodecsFor
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.ModRows
import com.gta2.android.port.settings.ModSlice
import com.gta2.android.port.settings.PropertyCodec
import com.gta2.android.port.settings.RowHandle
import com.gta2.android.port.settings.Slider

/** Whether the radar shows, its size as a percentage of its usual one, and whether the game's own arrows draw. */
internal data class RadarSettings(
    val mode: RadarMode = RadarMode.HIDDEN,
    val size: Int = 100,
    val arrows: HudArrows = HudArrows.SHOWN,
)

private const val PERCENT = 100f
private val SIZE = 50..200

/** The radar's settings, its rows on the Mods tab, and how they reach the game. */
internal object RadarMod : ModSlice<RadarSettings> {
    override val default = RadarSettings()
    override val codecs: List<PropertyCodec<RadarSettings, *>> =
        with(CodecsFor<RadarSettings>()) {
            listOf(
                bool("radar", { it.mode == RadarMode.SHOWN }, { s, v -> s.copy(mode = RadarMode.of(shown = v)) }),
                int("radarSize", { it.size }, { s, v -> s.copy(size = v) }),
                bool(
                    "hudArrows",
                    { it.arrows == HudArrows.SHOWN },
                    { s, v -> s.copy(arrows = HudArrows.of(shown = v)) },
                ),
            )
        }

    override fun normalised(settings: RadarSettings) = settings.copy(size = settings.size.coerceIn(SIZE))

    override fun addRows(rows: ModRows, settings: RadarSettings, edit: ((RadarSettings) -> RadarSettings) -> Unit) {
        var sizeRow: RowHandle? = null
        rows.addSwitch(
            "Radar",
            "A map of the area around you, with the arrows' targets on it",
            settings.mode == RadarMode.SHOWN,
        ) { shown ->
            sizeRow?.setUsable(shown)
            edit { it.copy(mode = RadarMode.of(shown)) }
        }
        sizeRow =
            rows
                .addSlider(
                    Slider("Radar size", "How big the radar is; 100% is its usual size", "%", SIZE),
                    settings.size,
                ) { size ->
                    edit { it.copy(size = size) }
                }
                .also { it.setUsable(settings.mode == RadarMode.SHOWN) }
        rows.addSwitch(
            "Disable arrows",
            "Hide the game's arrows to targets off screen; the radar still shows them. Arrows over a target on screen stay",
            settings.arrows == HudArrows.HIDDEN,
        ) { disabled ->
            edit { it.copy(arrows = HudArrows.of(shown = !disabled)) }
        }
    }

    override fun hidesHudArrows(settings: RadarSettings) = settings.arrows == HudArrows.HIDDEN

    override fun spareTouches(tapSlopPx: Float) = PauseMap.touches(tapSlopPx)

    override fun apply(settings: RadarSettings, game: GameSettings, budget: PowerBudget) {
        Radar.setRadar(settings.mode)
        Radar.setSize(settings.size / PERCENT)
        Radar.setHudArrows(settings.arrows)
    }
}
