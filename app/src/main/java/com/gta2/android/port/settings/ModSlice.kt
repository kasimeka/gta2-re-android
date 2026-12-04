package com.gta2.android.port.settings

import com.gta2.android.port.power.PowerBudget

/**
 * A mod's side of the settings (each mod in com.gta2.android.mods has one): its own value [S], kept in the settings
 * file under its [codecs]' keys, edited by its rows on the Mods tab and handed to the game by [apply]. A mod compiled
 * out is [Absent].
 */
interface ModSlice<S : Any> {
    val default: S
    val codecs: List<PropertyCodec<S, *>>

    /** Whether the rows grey out while another mod hides the game's HUD arrows ([hidesHudArrows]). */
    val needsHudArrows: Boolean
        get() = false

    /** [settings] within their limits. */
    fun normalised(settings: S): S = settings

    /** Adds the mod's rows, showing [settings]; [edit] changes the value being edited. */
    fun addRows(rows: ModRows, settings: S, edit: ((S) -> S) -> Unit)

    fun hidesHudArrows(settings: S): Boolean = false

    /**
     * Hands [settings] to the native side, with the rest of the [game]'s settings and the power [budget]. Game thread.
     */
    fun apply(settings: S, game: GameSettings, budget: PowerBudget)

    /** A mod compiled out: no settings, rows or effect. */
    object Absent : ModSlice<Unit> {
        override val default = Unit
        override val codecs: List<PropertyCodec<Unit, *>> = emptyList()

        override fun addRows(rows: ModRows, settings: Unit, edit: ((Unit) -> Unit) -> Unit) = Unit

        override fun apply(settings: Unit, game: GameSettings, budget: PowerBudget) = Unit
    }
}

/** The Mods tab, as a mod adds its rows to it. */
interface ModRows {
    fun addSwitch(title: String, summary: String, initial: Boolean, onChange: (Boolean) -> Unit)

    fun addSlider(slider: Slider, initial: Int, onChange: (Int) -> Unit)
}

/** A slider's title, its description, the unit shown after its value, and its range. */
class Slider(val title: String, val summary: String, val unit: String, val range: IntRange)

/** Each mod's settings, as its own value; a mod without one here has its [ModSlice.default]. */
class ModSettings private constructor(private val values: Map<ModSlice<*>, Any>) {
    @Suppress("UNCHECKED_CAST") // with() stores only a ModSlice<S>'s S under it
    operator fun <S : Any> get(mod: ModSlice<S>): S = values[mod] as S? ?: mod.default

    fun <S : Any> with(mod: ModSlice<S>, value: S) = ModSettings(values + (mod to value))

    fun normalised(): ModSettings = values.keys.fold(this) { all, mod -> all.normalisedFor(mod) }

    private fun <S : Any> normalisedFor(mod: ModSlice<S>) = with(mod, mod.normalised(get(mod)))

    override fun equals(other: Any?) = other is ModSettings && other.values == values

    override fun hashCode() = values.hashCode()

    override fun toString() = values.toString()

    companion object {
        val DEFAULTS = ModSettings(emptyMap())
    }
}
