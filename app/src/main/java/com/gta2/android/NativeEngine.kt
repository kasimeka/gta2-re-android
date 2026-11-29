package com.gta2.android

object NativeEngine {
    init {
        System.loadLibrary("gta2native")
    }

    external fun nativeStart(gameDir: String): Int
    external fun nativeSurfaceCreated()
    external fun nativeSurfaceChanged(width: Int, height: Int)
    external fun nativeDrawFrame(): Int
    external fun nativeSetKey(scancode: Int, vk: Int, down: Boolean, ch: Int)
    @Volatile
    var controlModeListener: ((ControlMode) -> Unit)? = null

    @Volatile
    var openGameSettingsListener: (() -> Unit)? = null

    @JvmStatic
    fun onControlModeChanged(mode: Int) {
        controlModeListener?.invoke(ControlMode.fromId(mode) ?: ControlMode.MENU)
    }

    @JvmStatic
    fun onOpenGameSettings() {
        openGameSettingsListener?.invoke()
    }

    /** Lowest HUD pixel left and right of the quadrant split, in view pixels; -1 when nothing is drawn there. */
    @Volatile
    var hudContentListener: ((left: Float, right: Float) -> Unit)? = null

    @JvmStatic
    fun onHudContentChanged(left: Float, right: Float) {
        hudContentListener?.invoke(left, right)
    }

    external fun nativeSetModernStick(dx: Float, dy: Float, active: Boolean)
    external fun nativeReleaseAllKeys()
    external fun nativeSetPaused(paused: Boolean)
    external fun nativeSetViewWidth(width: Int): Int
    external fun nativeSetCamera(mode: Int, heightBias: Float)
    external fun nativeSetInterpolation(on: Boolean)
    external fun nativeSetHudEdges(on: Boolean)
    external fun nativeSetDualScreen(on: Boolean)
    external fun nativeSetDualScreenPanels(
        leftL: Float, leftT: Float, leftR: Float, leftB: Float,
        rightL: Float, rightT: Float, rightR: Float, rightB: Float
    )
    external fun nativeSetViewportHudScale(scale: Float)
    external fun nativeSetHudScale(scale: Float)
    external fun nativeSetMasterVolume(volume: Int)
    external fun nativeApplyManagerSettings(
        lighting: Int,
        explodingScores: Int,
        maxFrameRate: Int,
        showPlayerNames: Int,
        textSpeed: Int,
        gamma: Int,
        sfxVol: Int,
        cdVol: Int,
        do3dSound: Int,
        playMovie: Int,
        fancyLighting: Int,
        dayNightCycle: Int
    )
    external fun nativeUnpackInstaller(exePath: String, outDir: String): Int
    external fun nativeShutdown()
}
