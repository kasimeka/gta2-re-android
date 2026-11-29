package com.gta2.android

import android.content.Context
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.util.Properties

private data class PropertyCodec<T>(
    val key: String,
    val get: (GameSettings) -> T,
    val set: (GameSettings, T) -> Unit,
    val encode: (T) -> String,
    val decode: (String) -> Result<T>
)

object SettingsStore {
    private fun boolCodec(
        key: String,
        get: (GameSettings) -> Boolean,
        set: (GameSettings, Boolean) -> Unit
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
        set: (GameSettings, Int) -> Unit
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
        set: (GameSettings, Float) -> Unit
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
        set: (GameSettings, ControlScheme) -> Unit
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
        boolCodec("widescreen", { it.widescreen }, { s, v -> s.widescreen = v }),
        boolCodec("modernCamera", { it.modernCamera }, { s, v -> s.modernCamera = v }),
        boolCodec("interpolation", { it.interpolation }, { s, v -> s.interpolation = v }),
        boolCodec("hudEdges", { it.hudEdges }, { s, v -> s.hudEdges = v }),
        boolCodec("showTouchControls", { it.showTouchControls }, { s, v -> s.showTouchControls = v }),
        boolCodec("modern8WayWalk", { it.modern8WayWalk }, { s, v -> s.modern8WayWalk = v }),
        schemeCodec("portraitScheme", { it.portraitScheme }, { s, v -> s.portraitScheme = v }),
        schemeCodec("landscapeScheme", { it.landscapeScheme }, { s, v -> s.landscapeScheme = v }),
        boolCodec("portraitDualScreen", { it.portraitDualScreen }, { s, v -> s.portraitDualScreen = v }),
        floatCodec("cameraBias", { it.cameraBias }, { s, v -> s.cameraBias = v }),
        intCodec("masterVolume", { it.masterVolume }, { s, v -> s.masterVolume = v }),
        intCodec("portraitTouchOpacity", { it.portraitTouchOpacity }, { s, v -> s.portraitTouchOpacity = v }),
        intCodec("landscapeTouchOpacity", { it.landscapeTouchOpacity }, { s, v -> s.landscapeTouchOpacity = v }),
        intCodec("portraitTouchScale", { it.portraitTouchScale }, { s, v -> s.portraitTouchScale = v }),
        intCodec("landscapeTouchScale", { it.landscapeTouchScale }, { s, v -> s.landscapeTouchScale = v }),
        intCodec("portraitHudScale", { it.portraitHudScale }, { s, v -> s.portraitHudScale = v }),
        intCodec("portraitViewportHudScale", { it.portraitViewportHudScale }, { s, v -> s.portraitViewportHudScale = v }),
        intCodec("landscapeHudScale", { it.landscapeHudScale }, { s, v -> s.landscapeHudScale = v }),
        intCodec("portraitZoom", { it.portraitZoom }, { s, v -> s.portraitZoom = v }),
        intCodec("landscapeZoom", { it.landscapeZoom }, { s, v -> s.landscapeZoom = v }),
        boolCodec("fancyLighting", { it.fancyLighting }, { s, v -> s.fancyLighting = v }),
        boolCodec("dayNightCycle", { it.dayNightCycle }, { s, v -> s.dayNightCycle = v }),
        boolCodec("duskLighting", { it.duskLighting }, { s, v -> s.duskLighting = v }),
        boolCodec("explodingScores", { it.explodingScores }, { s, v -> s.explodingScores = v }),
        boolCodec("maxFrameRate", { it.maxFrameRate }, { s, v -> s.maxFrameRate = v }),
        boolCodec("showPlayerNames", { it.showPlayerNames }, { s, v -> s.showPlayerNames = v }),
        boolCodec("do3dSound", { it.do3dSound }, { s, v -> s.do3dSound = v }),
        boolCodec("playIntroMovie", { it.playIntroMovie }, { s, v -> s.playIntroMovie = v }),
        intCodec("textSpeed", { it.textSpeed }, { s, v -> s.textSpeed = v }),
        intCodec("gamma", { it.gamma }, { s, v -> s.gamma = v }),
        intCodec("sfxVolume", { it.sfxVolume }, { s, v -> s.sfxVolume = v }),
        intCodec("musicVolume", { it.musicVolume }, { s, v -> s.musicVolume = v })
    )

    @Suppress("UNCHECKED_CAST")
    fun parseSettings(props: Properties): Pair<GameSettings, List<String>> {
        val out = GameSettings()
        val errors = mutableListOf<String>()
        for (codec in codecs) {
            val raw = props.getProperty(codec.key) ?: continue
            val c = codec as PropertyCodec<Any?>
            c.decode(raw)
                .onSuccess { c.set(out, it) }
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
