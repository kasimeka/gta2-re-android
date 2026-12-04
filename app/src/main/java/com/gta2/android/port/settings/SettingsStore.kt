package com.gta2.android.port.settings

import android.content.Context
import com.gta2.android.common.Orientation
import com.gta2.android.common.mediaFolderOf
import com.gta2.android.mods.birdseyecamera.CameraHeight
import com.gta2.android.mods.churcharrow.ChurchArrowMode
import com.gta2.android.mods.radar.HudArrows
import com.gta2.android.mods.radar.RadarMode
import com.gta2.android.port.controls.ControlScheme
import com.gta2.android.port.power.PowerSavingMode
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.util.Properties

/** Settings read from a file, and what in it could not be read (those keep their defaults). */
data class LoadedSettings(val settings: GameSettings, val errors: List<String>)

private class PropertyCodec<T>(
    val key: String,
    val get: (GameSettings) -> T,
    val set: (GameSettings, T) -> GameSettings,
    val encode: (T) -> String,
    val decode: (String) -> Result<T>,
) {
    /** [loaded] with this key's value from [props] when it has one. */
    fun read(props: Properties, loaded: LoadedSettings): LoadedSettings {
        val raw = props.getProperty(key) ?: return loaded
        return decode(raw)
            .fold(
                onSuccess = { loaded.copy(settings = set(loaded.settings, it)) },
                onFailure = { loaded.copy(errors = loaded.errors + (it.message ?: key)) },
            )
    }

    fun write(settings: GameSettings, props: Properties) {
        props.setProperty(key, encode(get(settings)))
    }
}

object SettingsStore {
    private const val FILE_NAME = "gta2_settings.properties"

    private fun boolCodec(
        key: String,
        get: (GameSettings) -> Boolean,
        set: (GameSettings, Boolean) -> GameSettings,
    ) =
        PropertyCodec(
            key = key,
            get = get,
            set = set,
            encode = { it.toString() },
            decode = { raw ->
                when (raw.lowercase()) {
                    "true" -> Result.success(true)
                    "false" -> Result.success(false)
                    else -> Result.failure(IllegalArgumentException("$key: invalid boolean '$raw'"))
                }
            },
        )

    private fun intCodec(
        key: String,
        get: (GameSettings) -> Int,
        set: (GameSettings, Int) -> GameSettings,
    ) =
        PropertyCodec(
            key = key,
            get = get,
            set = set,
            encode = { it.toString() },
            decode = { raw ->
                raw.toIntOrNull()?.let { Result.success(it) }
                    ?: Result.failure(IllegalArgumentException("$key: invalid int '$raw'"))
            },
        )

    /** An enum stored by its numeric id. */
    private fun <T> idCodec(
        key: String,
        get: (GameSettings) -> T,
        set: (GameSettings, T) -> GameSettings,
        idOf: (T) -> Int,
        fromId: (Int) -> T?,
    ) =
        PropertyCodec(
            key = key,
            get = get,
            set = set,
            encode = { idOf(it).toString() },
            decode = { raw ->
                val id =
                    raw.toIntOrNull()
                        ?: return@PropertyCodec Result.failure(IllegalArgumentException("$key: invalid id '$raw'"))
                fromId(id)?.let { Result.success(it) }
                    ?: Result.failure(IllegalArgumentException("$key: unknown id $id"))
            },
        )

    private fun keyPrefix(orientation: Orientation): String =
        when (orientation) {
            Orientation.PORTRAIT -> "portrait"
            Orientation.LANDSCAPE -> "landscape"
        }

    /** The settings kept for [o], under keys named after it ("portraitZoom", "landscapeZoom"). */
    private fun orientedCodecs(o: Orientation): List<PropertyCodec<*>> {
        val prefix = keyPrefix(o)
        return listOf(
            idCodec(
                "${prefix}Scheme",
                { it.of(o).scheme },
                { s, v -> s.with(o) { it.copy(scheme = v) } },
                { it.id },
                ControlScheme::fromId,
            ),
            intCodec(
                "${prefix}TouchOpacity",
                { it.of(o).touchOpacity },
                { s, v -> s.with(o) { it.copy(touchOpacity = v) } },
            ),
            intCodec("${prefix}TouchScale", { it.of(o).touchScale }, { s, v -> s.with(o) { it.copy(touchScale = v) } }),
            intCodec("${prefix}HudScale", { it.of(o).hudScale }, { s, v -> s.with(o) { it.copy(hudScale = v) } }),
            intCodec("${prefix}Zoom", { it.of(o).zoom }, { s, v -> s.with(o) { it.copy(zoom = v) } }),
        )
    }

    private val codecs: List<PropertyCodec<*>> =
        listOf(
            boolCodec("widescreen", { it.widescreen }, { s, v -> s.copy(widescreen = v) }),
            boolCodec(
                "birdsEyeCamera",
                { it.cameraHeight == CameraHeight.BIRDS_EYE },
                { s, v -> s.copy(cameraHeight = CameraHeight.of(birdsEye = v)) },
            ),
            boolCodec(
                "churchArrow",
                { it.churchArrow == ChurchArrowMode.SHOWN },
                { s, v -> s.copy(churchArrow = ChurchArrowMode.of(shown = v)) },
            ),
            boolCodec(
                "radar",
                { it.radar == RadarMode.SHOWN },
                { s, v -> s.copy(radar = RadarMode.of(shown = v)) },
            ),
            boolCodec("interpolation", { it.interpolation }, { s, v -> s.copy(interpolation = v) }),
            boolCodec("showTouchControls", { it.showTouchControls }, { s, v -> s.copy(showTouchControls = v) }),
            boolCodec("modern8WayWalk", { it.modern8WayWalk }, { s, v -> s.copy(modern8WayWalk = v) }),
            boolCodec("portraitDualScreen", { it.portraitDualScreen }, { s, v -> s.copy(portraitDualScreen = v) }),
            intCodec("masterVolume", { it.masterVolume }, { s, v -> s.copy(masterVolume = v) }),
            intCodec("spawnDistance", { it.spawnDistance }, { s, v -> s.copy(spawnDistance = v) }),
            intCodec("radarSize", { it.radarSize }, { s, v -> s.copy(radarSize = v) }),
            boolCodec(
                "hudArrows",
                { it.hudArrows == HudArrows.SHOWN },
                { s, v -> s.copy(hudArrows = HudArrows.of(shown = v)) },
            ),
            intCodec(
                "portraitViewportHudScale",
                { it.portraitViewportHudScale },
                { s, v -> s.copy(portraitViewportHudScale = v) },
            ),
            boolCodec("fancyLighting", { it.fancyLighting }, { s, v -> s.copy(fancyLighting = v) }),
            idCodec("timeOfDay", { it.timeOfDay }, { s, v -> s.copy(timeOfDay = v) }, { it.id }, TimeOfDay::fromId),
            idCodec(
                "powerSaving",
                { it.powerSaving },
                { s, v -> s.copy(powerSaving = v) },
                { it.id },
                PowerSavingMode::fromId,
            ),
            boolCodec("explodingScores", { it.explodingScores }, { s, v -> s.copy(explodingScores = v) }),
            boolCodec("maxFrameRate", { it.maxFrameRate }, { s, v -> s.copy(maxFrameRate = v) }),
            boolCodec("showPlayerNames", { it.showPlayerNames }, { s, v -> s.copy(showPlayerNames = v) }),
            boolCodec("do3dSound", { it.do3dSound }, { s, v -> s.copy(do3dSound = v) }),
            intCodec("textSpeed", { it.textSpeed }, { s, v -> s.copy(textSpeed = v) }),
            intCodec("gamma", { it.gamma }, { s, v -> s.copy(gamma = v) }),
            intCodec("sfxVolume", { it.sfxVolume }, { s, v -> s.copy(sfxVolume = v) }),
            intCodec("musicVolume", { it.musicVolume }, { s, v -> s.copy(musicVolume = v) }),
        ) + Orientation.entries.flatMap(::orientedCodecs)

    fun parseSettings(props: Properties): LoadedSettings =
        codecs.fold(LoadedSettings(GameSettings(), emptyList())) { loaded, codec -> codec.read(props, loaded) }

    fun toProperties(settings: GameSettings): Properties =
        Properties().apply {
            codecs.forEach { it.write(settings, this) }
        }

    fun fileIn(context: Context): File = File(mediaFolderOf(context), FILE_NAME)

    fun load(file: File): Result<LoadedSettings> {
        if (!file.exists()) {
            return Result.success(LoadedSettings(GameSettings(), emptyList()))
        }
        return runCatching {
            val props = Properties()
            FileInputStream(file).use { props.load(it) }
            parseSettings(props)
        }
    }

    fun save(file: File, settings: GameSettings): Result<Unit> = runCatching {
        val props = toProperties(settings)
        file.parentFile?.mkdirs()
        FileOutputStream(file).use { props.store(it, "GTA2 Android Settings") }
    }
}
