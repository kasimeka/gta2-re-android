package com.gta2.android.port.game

import com.gta2.android.common.Feature
import com.gta2.android.common.Orientation
import com.gta2.android.common.SurfaceSize
import com.gta2.android.mods.birdseyecamera.CameraHeight
import com.gta2.android.mods.churcharrow.ChurchArrowMode
import com.gta2.android.mods.radar.HudArrows
import com.gta2.android.mods.radar.RadarMode
import com.gta2.android.port.controls.OrientedControls
import com.gta2.android.port.controls.OverlayConfig
import com.gta2.android.port.controls.PortraitPanels
import com.gta2.android.port.controls.WalkStick
import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.settings.GameOptions
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.TimeOfDay

// The game's frame is 640 x 480; widescreen widens it to the surface's aspect, up to double.
private const val REF_HEIGHT = 480.0
private const val MIN_REF_WIDTH = 640
private const val MAX_REF_WIDTH = 1280

private const val PERCENT = 100f

/** The game's view for one surface: the width the game lays out in, and the orientation's zoom and HUD scale. */
internal class ViewConfig(val refWidth: Int, val zoom: Float, val hudScale: Float)

/** Everything the settings decide on the native side; [view] is null while there is no surface to fit. */
internal data class NativeConfig(
    val interpolation: Boolean,
    val cameraHeight: CameraHeight,
    val churchArrow: ChurchArrowMode,
    val radar: RadarMode,
    val radarSize: Float,
    val hudArrows: HudArrows,
    val spawnDistance: Float,
    val dualScreen: Boolean,
    val viewportHudScale: Float,
    val masterVolume: Int,
    val fancyLighting: Boolean,
    val dayNightCycle: Boolean,
    val options: GameOptions,
    val view: ViewConfig?,
)

internal fun viewFor(settings: GameSettings, size: SurfaceSize): ViewConfig {
    val refWidth =
        if (settings.widescreen) {
            (REF_HEIGHT * size.width / size.height).toInt().coerceIn(MIN_REF_WIDTH, MAX_REF_WIDTH) and 1.inv()
        } else {
            MIN_REF_WIDTH
        }
    val oriented = settings.of(size.orientation)
    return ViewConfig(refWidth, oriented.zoom / PERCENT, oriented.hudScale / PERCENT)
}

private fun dualScreen(settings: GameSettings, features: Set<Feature>): Boolean =
    Feature.DUAL_SCREEN in features && settings.portraitDualScreen

/** What [settings] ask of the native side, within what the power [budget] allows and this build's [features]. */
internal fun nativeConfig(settings: GameSettings, budget: PowerBudget, features: Set<Feature>, size: SurfaceSize?) =
    NativeConfig(
        interpolation = settings.interpolation && budget.interpolation,
        cameraHeight = settings.cameraHeight,
        churchArrow = settings.churchArrow,
        radar = settings.radar,
        radarSize = settings.radarSize / PERCENT,
        hudArrows = settings.hudArrows,
        spawnDistance = settings.spawnDistance / PERCENT,
        dualScreen = dualScreen(settings, features),
        viewportHudScale = settings.portraitViewportHudScale / PERCENT,
        masterVolume = settings.masterVolume,
        fancyLighting = settings.fancyLighting && budget.dynamicLighting,
        dayNightCycle = settings.timeOfDay == TimeOfDay.CYCLE,
        options =
            GameOptions(
                duskLighting = settings.timeOfDay.dusk,
                explodingScores = settings.explodingScores,
                maxFrameRate = settings.maxFrameRate,
                showPlayerNames = settings.showPlayerNames,
                textSpeed = settings.textSpeed,
                gamma = settings.gamma,
                sfxVolume = settings.sfxVolume,
                musicVolume = settings.musicVolume,
                do3dSound = Feature.SOUND_3D in features && settings.do3dSound,
            ),
        view = size?.let { viewFor(settings, it) },
    )

/** How [settings] set the touch controls up in this build ([features]). */
internal fun overlayConfig(settings: GameSettings, features: Set<Feature>): OverlayConfig {
    fun controls(o: Orientation) =
        settings.of(o).let { OrientedControls(it.touchOpacity / PERCENT, it.touchScale / PERCENT, it.scheme) }
    return OverlayConfig(
        walk = if (settings.modern8WayWalk) WalkStick.EIGHT_WAY else WalkStick.STEER_SLIDER,
        portrait = controls(Orientation.PORTRAIT),
        landscape = controls(Orientation.LANDSCAPE),
        portraitPanels = if (dualScreen(settings, features)) PortraitPanels.DUAL_SCREEN else PortraitPanels.OFF,
    )
}
