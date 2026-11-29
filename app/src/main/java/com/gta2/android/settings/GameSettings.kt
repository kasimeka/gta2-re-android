package com.gta2.android.settings

import com.gta2.android.controls.ControlScheme
import com.gta2.android.power.PowerSavingMode

/** Every user setting; immutable, so the dialog edits a copy and Apply hands back the new value. */
data class GameSettings(
    val widescreen: Boolean = true,
    val powerSaving: PowerSavingMode = PowerSavingMode.WITH_BATTERY_SAVER,
    val birdsEyeCamera: Boolean = false,
    val interpolation: Boolean = true,
    val hudEdges: Boolean = true,
    val showTouchControls: Boolean = true,
    val modern8WayWalk: Boolean = true,
    val portraitScheme: ControlScheme = ControlScheme.CLASSIC,
    val landscapeScheme: ControlScheme = ControlScheme.CLASSIC,
    val portraitDualScreen: Boolean = true,
    val masterVolume: Int = 100,
    val portraitTouchOpacity: Int = 65,
    val landscapeTouchOpacity: Int = 30,
    val portraitTouchScale: Int = 75,
    val landscapeTouchScale: Int = 75,
    val portraitHudScale: Int = 180,
    val portraitViewportHudScale: Int = 100,
    val landscapeHudScale: Int = 90,
    val portraitZoom: Int = 200,
    val landscapeZoom: Int = 100,
    // Game Settings
    val fancyLighting: Boolean = true,
    val timeOfDay: TimeOfDay = TimeOfDay.CYCLE,
    val explodingScores: Boolean = true,
    val maxFrameRate: Boolean = true,
    val showPlayerNames: Boolean = true,
    val do3dSound: Boolean = true,
    val playIntroMovie: Boolean = true,
    val textSpeed: Int = 3,
    val gamma: Int = 10,
    val sfxVolume: Int = 127,
    val musicVolume: Int = 100
)
