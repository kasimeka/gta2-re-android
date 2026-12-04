package com.gta2.android.port.settings

import com.gta2.android.common.Feature
import com.gta2.android.common.Orientation
import com.gta2.android.mods.birdseyecamera.CameraHeight
import com.gta2.android.mods.churcharrow.ChurchArrowMode
import com.gta2.android.mods.radar.HudArrows
import com.gta2.android.mods.radar.RadarMode
import com.gta2.android.port.controls.ControlScheme
import com.gta2.android.port.power.PowerSavingMode

/** The settings kept for each orientation; percentages. */
data class OrientedSettings(
    val scheme: ControlScheme,
    val touchOpacity: Int,
    val touchScale: Int,
    val hudScale: Int,
    val zoom: Int,
) {
    internal fun normalised() =
        copy(
            touchOpacity = touchOpacity.coerceIn(SettingLimits.TOUCH_OPACITY),
            touchScale = touchScale.coerceIn(SettingLimits.TOUCH_SCALE),
            hudScale = hudScale.coerceIn(SettingLimits.HUD_SCALE),
            zoom = zoom.coerceIn(SettingLimits.ZOOM),
        )
}

/** Every user setting; immutable, so the dialog edits a copy and Apply hands back the new value. */
data class GameSettings(
    val widescreen: Boolean = true,
    val powerSaving: PowerSavingMode = PowerSavingMode.WITH_BATTERY_SAVER,
    val cameraHeight: CameraHeight = CameraHeight.RISING,
    val churchArrow: ChurchArrowMode = ChurchArrowMode.HIDDEN,
    val radar: RadarMode = RadarMode.HIDDEN,
    val radarSize: Int = 100,
    val hudArrows: HudArrows = HudArrows.SHOWN,
    val spawnDistance: Int = 100,
    val interpolation: Boolean = true,
    val showTouchControls: Boolean = true,
    val modern8WayWalk: Boolean = true,
    val portrait: OrientedSettings =
        OrientedSettings(ControlScheme.CLASSIC, touchOpacity = 100, touchScale = 80, hudScale = 160, zoom = 150),
    val landscape: OrientedSettings =
        OrientedSettings(ControlScheme.CLASSIC, touchOpacity = 60, touchScale = 75, hudScale = 90, zoom = 120),
    val portraitDualScreen: Boolean = true,
    val masterVolume: Int = 60,
    val portraitViewportHudScale: Int = 90,
    val fancyLighting: Boolean = false,
    val timeOfDay: TimeOfDay = TimeOfDay.CYCLE,
    val explodingScores: Boolean = true,
    val maxFrameRate: Boolean = true,
    val showPlayerNames: Boolean = true,
    val do3dSound: Boolean = true,
    val textSpeed: Int = 3,
    val gamma: Int = 10,
    val sfxVolume: Int = 127,
    val musicVolume: Int = 100,
) {
    internal fun of(orientation: Orientation): OrientedSettings =
        when (orientation) {
            Orientation.PORTRAIT -> portrait
            Orientation.LANDSCAPE -> landscape
        }

    internal fun with(orientation: Orientation, change: (OrientedSettings) -> OrientedSettings): GameSettings =
        when (orientation) {
            Orientation.PORTRAIT -> copy(portrait = change(portrait))
            Orientation.LANDSCAPE -> copy(landscape = change(landscape))
        }

    /** Every value within its limits, and a time of day this build ([features]) can show. */
    internal fun normalised(features: Set<Feature>): GameSettings =
        copy(
            portrait = portrait.normalised(),
            landscape = landscape.normalised(),
            masterVolume = masterVolume.coerceIn(SettingLimits.VOLUME),
            spawnDistance = spawnDistance.coerceIn(SettingLimits.SPAWN_DISTANCE),
            radarSize = radarSize.coerceIn(SettingLimits.RADAR_SIZE),
            portraitViewportHudScale = portraitViewportHudScale.coerceIn(SettingLimits.VIEWPORT_HUD_SCALE),
            timeOfDay =
                when (timeOfDay) {
                    TimeOfDay.CYCLE -> if (Feature.FANCY_LIGHTING in features) TimeOfDay.CYCLE else TimeOfDay.DUSK
                    TimeOfDay.DUSK,
                    TimeOfDay.NOON -> timeOfDay
                },
            textSpeed = textSpeed.coerceIn(SettingLimits.TEXT_SPEED),
            gamma = gamma.coerceIn(SettingLimits.GAMMA),
            sfxVolume = sfxVolume.coerceIn(SettingLimits.VOLUME),
            musicVolume = musicVolume.coerceIn(SettingLimits.VOLUME),
        )
}

/** The range each numeric setting may take. */
internal object SettingLimits {
    val ZOOM = 100..300
    val SPAWN_DISTANCE = 50..200
    val RADAR_SIZE = 50..200
    val HUD_SCALE = 50..300
    val VIEWPORT_HUD_SCALE = 50..150
    val TOUCH_OPACITY = 0..100
    val TOUCH_SCALE = 40..130
    val VOLUME = 0..127
    val GAMMA = 0..20
    val TEXT_SPEED = 1..5
}
