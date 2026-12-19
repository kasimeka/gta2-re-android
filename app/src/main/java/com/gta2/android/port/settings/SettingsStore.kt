package com.gta2.android.port.settings

import android.content.Context
import com.gta2.android.common.Orientation
import com.gta2.android.common.mediaFolderOf
import com.gta2.android.port.controls.ControlScheme
import com.gta2.android.port.power.PowerSavingMode
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.util.Properties

/** Settings read from a file, and what in it could not be read (those keep their defaults). */
internal data class LoadedSettings(val settings: GameSettings, val errors: List<String>)

internal object SettingsStore {
    private const val FILE_NAME = "gta2_settings.properties"

    private fun keyPrefix(orientation: Orientation): String =
        when (orientation) {
            Orientation.PORTRAIT -> "portrait"
            Orientation.LANDSCAPE -> "landscape"
        }

    /** The settings kept for [o], under keys named after it ("portraitZoom", "landscapeZoom"). */
    private fun orientedCodecs(o: Orientation): List<PropertyCodec<GameSettings, *>> {
        val prefix = keyPrefix(o)
        return with(CodecsFor<GameSettings>()) {
            listOf(
                id(
                    "${prefix}Scheme",
                    { it.of(o).scheme },
                    { s, v -> s.with(o) { it.copy(scheme = v) } },
                    { it.id },
                    ControlScheme::fromId,
                ),
                int(
                    "${prefix}TouchOpacity",
                    { it.of(o).touchOpacity },
                    { s, v -> s.with(o) { it.copy(touchOpacity = v) } },
                ),
                int("${prefix}TouchScale", { it.of(o).touchScale }, { s, v -> s.with(o) { it.copy(touchScale = v) } }),
                int("${prefix}HudScale", { it.of(o).hudScale }, { s, v -> s.with(o) { it.copy(hudScale = v) } }),
                int("${prefix}Zoom", { it.of(o).zoom }, { s, v -> s.with(o) { it.copy(zoom = v) } }),
            )
        }
    }

    private val codecs: List<PropertyCodec<GameSettings, *>> =
        with(CodecsFor<GameSettings>()) {
            listOf<PropertyCodec<GameSettings, *>>(
                bool("widescreen", { it.widescreen }, { s, v -> s.copy(widescreen = v) }),
                bool("interpolation", { it.interpolation }, { s, v -> s.copy(interpolation = v) }),
                bool("showTouchControls", { it.showTouchControls }, { s, v -> s.copy(showTouchControls = v) }),
                bool("modern8WayWalk", { it.modern8WayWalk }, { s, v -> s.copy(modern8WayWalk = v) }),
                bool("portraitDualScreen", { it.portraitDualScreen }, { s, v -> s.copy(portraitDualScreen = v) }),
                int("masterVolume", { it.masterVolume }, { s, v -> s.copy(masterVolume = v) }),
                int(
                    "portraitViewportHudScale",
                    { it.portraitViewportHudScale },
                    { s, v -> s.copy(portraitViewportHudScale = v) },
                ),
                id(
                    "powerSaving",
                    { it.powerSaving },
                    { s, v -> s.copy(powerSaving = v) },
                    { it.id },
                    PowerSavingMode::fromId,
                ),
                bool("explodingScores", { it.explodingScores }, { s, v -> s.copy(explodingScores = v) }),
                bool("maxFrameRate", { it.maxFrameRate }, { s, v -> s.copy(maxFrameRate = v) }),
                bool("showPlayerNames", { it.showPlayerNames }, { s, v -> s.copy(showPlayerNames = v) }),
                bool("do3dSound", { it.do3dSound }, { s, v -> s.copy(do3dSound = v) }),
                int("textSpeed", { it.textSpeed }, { s, v -> s.copy(textSpeed = v) }),
                int("gamma", { it.gamma }, { s, v -> s.copy(gamma = v) }),
                int("sfxVolume", { it.sfxVolume }, { s, v -> s.copy(sfxVolume = v) }),
                int("musicVolume", { it.musicVolume }, { s, v -> s.copy(musicVolume = v) }),
                PropertyCodec(
                    key = "language",
                    get = { it.language },
                    set = { s, v -> s.copy(language = v) },
                    encode = LanguageChoice::idOf,
                    decode = { raw ->
                        LanguageChoice.fromId(raw)?.let { Result.success(it) }
                            ?: Result.failure(IllegalArgumentException("language: unknown '$raw'"))
                    },
                ),
            )
        } + Orientation.entries.flatMap(::orientedCodecs)

    /** The settings in [props], each of [mods]' under its own keys. */
    fun parseSettings(props: Properties, mods: List<ModSlice<*>>): LoadedSettings {
        val (core, errors) = readAll(codecs, props, GameSettings())
        return mods.fold(LoadedSettings(core, errors)) { loaded, mod -> readMod(mod, props, loaded) }
    }

    private fun <S : Any> readMod(mod: ModSlice<S>, props: Properties, loaded: LoadedSettings): LoadedSettings {
        val (value, errors) = readAll(mod.codecs, props, mod.default)
        val settings = loaded.settings
        return LoadedSettings(settings.copy(mods = settings.mods.with(mod, value)), loaded.errors + errors)
    }

    fun toProperties(settings: GameSettings, mods: List<ModSlice<*>>): Properties =
        Properties().apply {
            codecs.forEach { it.write(settings, this) }
            mods.forEach { writeMod(it, settings.mods, this) }
        }

    private fun <S : Any> writeMod(mod: ModSlice<S>, all: ModSettings, props: Properties) =
        mod.codecs.forEach { it.write(all[mod], props) }

    fun fileIn(context: Context): File = File(mediaFolderOf(context), FILE_NAME)

    fun load(file: File, mods: List<ModSlice<*>>): Result<LoadedSettings> {
        if (!file.exists()) {
            return Result.success(LoadedSettings(GameSettings(), emptyList()))
        }
        return runCatching {
            val props = Properties()
            FileInputStream(file).use { props.load(it) }
            parseSettings(props, mods)
        }
    }

    fun save(file: File, settings: GameSettings, mods: List<ModSlice<*>>): Result<Unit> = runCatching {
        val props = toProperties(settings, mods)
        file.parentFile?.mkdirs()
        FileOutputStream(file).use { props.store(it, "GTA2 Android Settings") }
    }
}
