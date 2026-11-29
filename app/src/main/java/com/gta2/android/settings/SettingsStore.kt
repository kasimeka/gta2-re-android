package com.gta2.android.settings

import android.content.Context
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.util.Properties
import com.gta2.android.controls.ControlScheme

private data class PropertyCodec<T>(
    val key: String,
    val get: (GameSettings) -> T,
    val set: (GameSettings, T) -> GameSettings,
    val encode: (T) -> String,
    val decode: (String) -> Result<T>
)

object SettingsStore {
    private fun boolCodec(
        key: String,
        get: (GameSettings) -> Boolean,
        set: (GameSettings, Boolean) -> GameSettings
    ) = PropertyCodec(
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
        }
    )

    private fun intCodec(
        key: String,
        get: (GameSettings) -> Int,
        set: (GameSettings, Int) -> GameSettings
    ) = PropertyCodec(
        key = key,
        get = get,
        set = set,
        encode = { it.toString() },
        decode = { raw ->
            raw.toIntOrNull()?.let { Result.success(it) }
                ?: Result.failure(IllegalArgumentException("$key: invalid int '$raw'"))
        }
    )

    private fun floatCodec(
        key: String,
        get: (GameSettings) -> Float,
        set: (GameSettings, Float) -> GameSettings
    ) = PropertyCodec(
        key = key,
        get = get,
        set = set,
        encode = { it.toString() },
        decode = { raw ->
            raw.toFloatOrNull()?.let { Result.success(it) }
                ?: Result.failure(IllegalArgumentException("$key: invalid float '$raw'"))
        }
    )

    private fun schemeCodec(
        key: String,
        get: (GameSettings) -> ControlScheme,
        set: (GameSettings, ControlScheme) -> GameSettings
    ) = PropertyCodec(
        key = key,
        get = get,
        set = set,
        encode = { it.id.toString() },
        decode = { raw ->
            val id = raw.toIntOrNull()
                ?: return@PropertyCodec Result.failure(IllegalArgumentException("$key: invalid scheme id '$raw'"))
            ControlScheme.fromId(id)?.let { Result.success(it) }
                ?: Result.failure(IllegalArgumentException("$key: unknown scheme id $id"))
        }
    )

    private val codecs: List<PropertyCodec<*>> = listOf(
        boolCodec("widescreen", { it.widescreen }, { s, v -> s.copy(widescreen = v) }),
        boolCodec("modernCamera", { it.modernCamera }, { s, v -> s.copy(modernCamera = v) }),
        boolCodec("birdsEyeCamera", { it.birdsEyeCamera }, { s, v -> s.copy(birdsEyeCamera = v) }),
        boolCodec("interpolation", { it.interpolation }, { s, v -> s.copy(interpolation = v) }),
        boolCodec("hudEdges", { it.hudEdges }, { s, v -> s.copy(hudEdges = v) }),
        boolCodec("showTouchControls", { it.showTouchControls }, { s, v -> s.copy(showTouchControls = v) }),
        boolCodec("modern8WayWalk", { it.modern8WayWalk }, { s, v -> s.copy(modern8WayWalk = v) }),
        schemeCodec("portraitScheme", { it.portraitScheme }, { s, v -> s.copy(portraitScheme = v) }),
        schemeCodec("landscapeScheme", { it.landscapeScheme }, { s, v -> s.copy(landscapeScheme = v) }),
        boolCodec("portraitDualScreen", { it.portraitDualScreen }, { s, v -> s.copy(portraitDualScreen = v) }),
        floatCodec("cameraBias", { it.cameraBias }, { s, v -> s.copy(cameraBias = v) }),
        intCodec("masterVolume", { it.masterVolume }, { s, v -> s.copy(masterVolume = v) }),
        intCodec("portraitTouchOpacity", { it.portraitTouchOpacity }, { s, v -> s.copy(portraitTouchOpacity = v) }),
        intCodec("landscapeTouchOpacity", { it.landscapeTouchOpacity }, { s, v -> s.copy(landscapeTouchOpacity = v) }),
        intCodec("portraitTouchScale", { it.portraitTouchScale }, { s, v -> s.copy(portraitTouchScale = v) }),
        intCodec("landscapeTouchScale", { it.landscapeTouchScale }, { s, v -> s.copy(landscapeTouchScale = v) }),
        intCodec("portraitHudScale", { it.portraitHudScale }, { s, v -> s.copy(portraitHudScale = v) }),
        intCodec("portraitViewportHudScale", { it.portraitViewportHudScale }, { s, v -> s.copy(portraitViewportHudScale = v) }),
        intCodec("landscapeHudScale", { it.landscapeHudScale }, { s, v -> s.copy(landscapeHudScale = v) }),
        intCodec("portraitZoom", { it.portraitZoom }, { s, v -> s.copy(portraitZoom = v) }),
        intCodec("landscapeZoom", { it.landscapeZoom }, { s, v -> s.copy(landscapeZoom = v) }),
        boolCodec("fancyLighting", { it.fancyLighting }, { s, v -> s.copy(fancyLighting = v) }),
        boolCodec("dayNightCycle", { it.dayNightCycle }, { s, v -> s.copy(dayNightCycle = v) }),
        boolCodec("duskLighting", { it.duskLighting }, { s, v -> s.copy(duskLighting = v) }),
        boolCodec("explodingScores", { it.explodingScores }, { s, v -> s.copy(explodingScores = v) }),
        boolCodec("maxFrameRate", { it.maxFrameRate }, { s, v -> s.copy(maxFrameRate = v) }),
        boolCodec("showPlayerNames", { it.showPlayerNames }, { s, v -> s.copy(showPlayerNames = v) }),
        boolCodec("do3dSound", { it.do3dSound }, { s, v -> s.copy(do3dSound = v) }),
        boolCodec("playIntroMovie", { it.playIntroMovie }, { s, v -> s.copy(playIntroMovie = v) }),
        intCodec("textSpeed", { it.textSpeed }, { s, v -> s.copy(textSpeed = v) }),
        intCodec("gamma", { it.gamma }, { s, v -> s.copy(gamma = v) }),
        intCodec("sfxVolume", { it.sfxVolume }, { s, v -> s.copy(sfxVolume = v) }),
        intCodec("musicVolume", { it.musicVolume }, { s, v -> s.copy(musicVolume = v) })
    )

    @Suppress("UNCHECKED_CAST")
    fun parseSettings(props: Properties): Pair<GameSettings, List<String>> {
        var out = GameSettings()
        val errors = mutableListOf<String>()
        for (codec in codecs) {
            val raw = props.getProperty(codec.key) ?: continue
            val c = codec as PropertyCodec<Any?>
            c.decode(raw)
                .onSuccess { out = c.set(out, it) }
                .onFailure { errors.add(it.message ?: codec.key) }
        }
        return out to errors
    }

    @Suppress("UNCHECKED_CAST")
    fun toProperties(settings: GameSettings): Properties = Properties().apply {
        for (codec in codecs) {
            val c = codec as PropertyCodec<Any?>
            setProperty(c.key, c.encode(c.get(settings)))
        }
    }

    @Suppress("DEPRECATION")
    private fun settingsFile(context: Context): File {
        val dir = context.externalMediaDirs.firstOrNull()
            ?: context.getExternalFilesDir(null)
            ?: context.filesDir
        dir.mkdirs()
        return File(dir, "gta2_settings.properties")
    }

    fun load(context: Context): Result<Pair<GameSettings, List<String>>> {
        val file = settingsFile(context)
        if (!file.exists()) {
            return Result.success(GameSettings() to emptyList())
        }
        return runCatching {
            val props = Properties()
            FileInputStream(file).use { props.load(it) }
            parseSettings(props)
        }
    }

    fun save(context: Context, settings: GameSettings): Result<Unit> = runCatching {
        val props = toProperties(settings)
        FileOutputStream(settingsFile(context)).use { props.store(it, "GTA2 Android Settings") }
    }
}
