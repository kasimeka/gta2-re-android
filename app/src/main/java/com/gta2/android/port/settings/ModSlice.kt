package com.gta2.android.port.settings

import android.content.Context
import com.gta2.android.port.controls.SpareTouches
import com.gta2.android.port.power.PowerBudget

/**
 * A mod (each in com.gta2.android.mods has one): its own value [S], kept in the settings file under its [codecs]' keys,
 * edited by its rows on the Mods tab and handed to the game by [apply]. The build lists the mods it has in
 * com.gta2.android.mods.Mods (app/build.gradle.kts generates it); one compiled out is not built at all.
 */
internal interface ModSlice<S : Any> {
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

    fun menuAction(settings: S): ((Context) -> Unit)? = null

    fun scoreboardOverlay(context: Context): ScoreboardOverlay? = null

    interface ScoreboardOverlay {
        val overlayView: android.view.View?
            get() = null

        fun toggle()

        fun setOnActiveChanged(listener: (Boolean) -> Unit)

        /** Where the game's view ends, in view pixels (above the dual-screen HUD panels, or the bottom). */
        fun setGameViewBottom(px: Float) = Unit
    }

    /**
     * The touches the mod takes that the touch controls leave (the radar's pause map), or none; [tapSlopPx] is how far
     * a tap may wander, in view pixels.
     */
    fun spareTouches(tapSlopPx: Float): SpareTouches? = null
}

/** A row on the Mods tab whose usability can be toggled when another row changes. */
internal fun interface RowHandle {
    fun setUsable(usable: Boolean)
}

/** The Mods tab, as a mod adds its rows to it. */
internal interface ModRows {
    fun addSwitch(title: String, summary: String, initial: Boolean, onChange: (Boolean) -> Unit): RowHandle

    fun addSlider(slider: Slider, initial: Int, onChange: (Int) -> Unit): RowHandle

    fun <T> addChoice(title: String, choices: List<Choice<T>>, initial: T, onChange: (T) -> Unit)

    fun addButton(title: String, summary: String, buttonLabel: String, onClick: (Context) -> Unit): RowHandle
}

/** One of a choice row's options: its value, its label and the description under it. */
internal class Choice<T>(val value: T, val label: String, val summary: String)

/** A slider's title, its description, the unit shown after its value, and its range. */
internal class Slider(val title: String, val summary: String, val unit: String, val range: IntRange)

/** Each mod's settings, as its own value; a mod without one here has its [ModSlice.default]. */
internal class ModSettings private constructor(private val values: Map<ModSlice<*>, Any>) {
    @Suppress("UNCHECKED_CAST") // with() stores only a ModSlice<S>'s S under it
    operator fun <S : Any> get(mod: ModSlice<S>): S = values[mod] as S? ?: mod.default

    fun <S : Any> with(mod: ModSlice<S>, value: S) = ModSettings(values + (mod to value))

    fun normalised(): ModSettings = values.keys.fold(this) { all, mod -> all.normalisedFor(mod) }

    private fun <S : Any> normalisedFor(mod: ModSlice<S>) = with(mod, mod.normalised(get(mod)))

    override fun equals(other: Any?) = other is ModSettings && other.values == values

    override fun hashCode() = values.hashCode()

    override fun toString() = values.toString()

    @Suppress("UNCHECKED_CAST")
    fun <S : Any> menuAction(mod: ModSlice<S>): ((Context) -> Unit)? = mod.menuAction(this[mod])

    companion object {
        val DEFAULTS = ModSettings(emptyMap())
    }
}
