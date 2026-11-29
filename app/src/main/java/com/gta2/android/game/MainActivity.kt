package com.gta2.android.game

import android.content.Intent
import android.graphics.Color
import android.opengl.GLSurfaceView
import android.os.Build
import android.os.Bundle
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.FrameLayout
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.graphics.drawable.toDrawable
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import com.gta2.android.BuildConfig
import com.gta2.android.controls.ControlMode
import com.gta2.android.controls.ControlsNative
import com.gta2.android.controls.GameStyle
import com.gta2.android.controls.GamepadInput
import com.gta2.android.controls.TextEntryInput
import com.gta2.android.controls.TouchControlsOverlay
import com.gta2.android.dualscreen.DualScreenNative
import com.gta2.android.dualscreen.TopInset
import com.gta2.android.gamedataimport.GameDataImportScreen
import com.gta2.android.gamedataimport.findGameDataDir
import com.gta2.android.hud.HudNative
import com.gta2.android.lighting.LightingNative
import com.gta2.android.power.PowerBudget
import com.gta2.android.power.PowerSaving
import com.gta2.android.rendering.DisplayRefresh
import com.gta2.android.rendering.FramePacer
import com.gta2.android.rendering.RenderingNative
import com.gta2.android.settings.GameSettings
import com.gta2.android.settings.SettingsDialog
import com.gta2.android.settings.SettingsNative
import com.gta2.android.settings.SettingsStore
import com.gta2.android.settings.TimeOfDay
import com.gta2.android.sound.SoundNative
import com.gta2.android.sound3d.Sound3dNative
import com.gta2.android.sound3d.Spatialization
import java.io.File
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class MainActivity : AppCompatActivity() {

    private lateinit var rootLayout: FrameLayout
    private var glView: GLSurfaceView? = null
    private var touchOverlay: TouchControlsOverlay? = null
    private var settings = GameSettings()
    private var gameRunning = false
    private var settingsDialogOpen = false
    private val gamepad = GamepadInput()

    // What the battery allows now (power slice); read on the GL thread.
    @Volatile
    internal var powerBudget = PowerSaving.budget(frugalMode = false)
    internal val framePacer = FramePacer()
    private val importScreen: GameDataImportScreen by lazy {
        GameDataImportScreen(this, rootLayout, pickFolder = { pickFolderLauncher.launch(null) }, onGameDataReady = ::launchGame)
    }

    private val pickFolderLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocumentTree()
    ) { treeUri ->
        if (treeUri != null) {
            try {
                contentResolver.takePersistableUriPermission(
                    treeUri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION
                )
            } catch (_: Exception) {
            }
            importScreen.importFromTreeUri(treeUri)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        SettingsStore.load(this).onSuccess { (loaded, _) -> settings = loaded }
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        enableImmersiveFullscreen()
        applyPowerBudget()
        PowerSaving.track(this) { if (gameRunning) applySettings() else applyPowerBudget() }

        rootLayout = FrameLayout(this).apply {
            setBackgroundColor(Color.BLACK)
        }
        setContentView(rootLayout)
        TopInset.track(rootLayout) { update -> glView?.queueEvent(update) }
        if (BuildConfig.SOUND_3D) {
            Spatialization.track(this) { if (gameRunning) applySpatialization() }
        }

        val gameDir = findGameDataDir(this)
        if (gameDir != null) {
            launchGame(gameDir)
        } else {
            importScreen.show()
        }
    }

    private fun enableImmersiveFullscreen() {
        // Draw under the camera cutout even while the status bar shows (the system keyboard brings it back);
        // by default that strip is left to the window background, a white band over the game.
        window.attributes = window.attributes.apply {
            layoutInDisplayCutoutMode = if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
            } else {
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
            }
        }
        window.setBackgroundDrawable(Color.BLACK.toDrawable())
        WindowCompat.setDecorFitsSystemWindows(window, false)
        val controller = WindowInsetsControllerCompat(window, window.decorView)
        controller.hide(WindowInsetsCompat.Type.systemBars())
        // Wherever a bar still shows, a black one with light icons.
        controller.isAppearanceLightStatusBars = false
        @Suppress("DEPRECATION")
        window.statusBarColor = Color.BLACK
        controller.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
    }

    /**
     * With the status bar hidden while the keyboard is up, HyperOS draws its own light "fake" status bar over the top
     * of the game. Showing the real one (transparent over the game's black, light icons) while typing avoids it.
     */
    private fun showStatusBarForTyping(typing: Boolean) {
        val controller = WindowInsetsControllerCompat(window, window.decorView)
        if (typing) {
            controller.show(WindowInsetsCompat.Type.statusBars())
        } else {
            enableImmersiveFullscreen()
        }
    }

    private fun launchGame(gameDir: File) {
        File(gameDir, "player").mkdirs()
        rootLayout.removeAllViews()
        val surfaceView = GLSurfaceView(this).apply {
            setEGLContextClientVersion(3)
            preserveEGLContextOnPause = true
            setRenderer(object : GLSurfaceView.Renderer {
                override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                    GameNative.surfaceCreated()
                    if (!gameRunning) {
                        val rc = GameNative.start(gameDir.absolutePath)
                        gameRunning = (rc == 0)
                        if (gameRunning) {
                            applySettings()
                        }
                    }
                }

                override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                    GameNative.surfaceChanged(width, height)
                    updateViewWidth(width, height)
                    requestSurfaceRate()
                }

                override fun onDrawFrame(gl: GL10?) {
                    framePacer.waitForNextFrame()
                    if (gameRunning && framePacer.updateContent(GameScreen.fromId(GameNative.drawFrame()).cap)) {
                        requestSurfaceRate()
                    }
                }
            })
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        }

        val overlay = TouchControlsOverlay(
            context = this,
            onKey = { dik, vk, down, ch -> ControlsNative.setKey(dik, vk, down, ch) },
            onModernStick = { dx, dy, active -> ControlsNative.setStick(dx, dy, active) },
            onOpenSettings = { openSettingsDialog(openManagerTab = false) }
        )

        glView = surfaceView
        touchOverlay = overlay
        GameStyle.loadAsync(gameDir) { style -> runOnUiThread { touchOverlay?.gameStyle = style } }
        // Typed text goes to the game as key taps; the overlay shows its menu buttons meanwhile.
        val textInput = TextEntryInput(this) { key ->
            ControlsNative.setKey(key.dik, key.vk, true, key.ch)
            ControlsNative.setKey(key.dik, key.vk, false, key.ch)
        }
        ControlsNative.controlModeListener = { mode ->
            runOnUiThread {
                touchOverlay?.controlMode = if (mode == ControlMode.TEXT_ENTRY) ControlMode.MENU else mode
                textInput.setActive(mode == ControlMode.TEXT_ENTRY)
                showStatusBarForTyping(mode == ControlMode.TEXT_ENTRY)
            }
        }
        DualScreenNative.hudContentListener = { left, right ->
            runOnUiThread { touchOverlay?.setHudContentBottoms(left, right) }
        }
        SettingsNative.openGameSettingsListener = {
            runOnUiThread { openSettingsDialog(openManagerTab = true) }
        }
        rootLayout.addView(surfaceView)
        rootLayout.addView(overlay)
        // The game's renderer draws the controls; the overlay hands it their look on the GL thread.
        overlay.onGlThread = { call -> surfaceView.queueEvent(call) }
        rootLayout.addView(textInput, FrameLayout.LayoutParams(1, 1))
    }

    private fun openSettingsDialog(openManagerTab: Boolean = false) {
        if (settingsDialogOpen) return
        settingsDialogOpen = true
        touchOverlay?.releaseAll()
        glView?.queueEvent {
            ControlsNative.releaseAllKeys()
            GameNative.setPaused(true)
        }
        SettingsDialog.show(
            this,
            settings,
            openManagerTab = openManagerTab,
            onDismiss = {
                settingsDialogOpen = false
                glView?.queueEvent {
                    ControlsNative.releaseAllKeys()
                    GameNative.setPaused(false)
                }
            }
        ) { updated ->
            settings = updated
            applySettings()
        }
    }

    internal fun updateViewWidth(surfaceW: Int, surfaceH: Int) {
        if (!gameRunning) return
        val refW = if (settings.widescreen && surfaceH > 0) {
            ((480.0 * surfaceW / surfaceH).toInt()).coerceIn(640, 1280) and 1.inv()
        } else {
            640
        }
        val isLandscape = surfaceW > surfaceH
        val zoomScale = (if (isLandscape) settings.landscapeZoom else settings.portraitZoom) / 100f
        RenderingNative.setCameraZoom(zoomScale)
        HudNative.setHudScale((if (isLandscape) settings.landscapeHudScale else settings.portraitHudScale) / 100f)
        touchOverlay?.controlsScale = (if (isLandscape) settings.landscapeTouchScale else settings.portraitTouchScale) / 100f
        RenderingNative.setViewWidth(refW)
    }

    /** Works out what the battery allows (the power slice) and applies the display side of it. */
    private fun applyPowerBudget(): PowerBudget {
        val frugal = PowerSaving.isFrugal(settings.powerSaving, PowerSaving.batterySaverOn(this))
        val budget = PowerSaving.budget(frugal)
        powerBudget = budget
        framePacer.budget = budget.frameCap
        // Window attributes only change on the UI thread; applySettings also runs on the GL thread at start.
        runOnUiThread { DisplayRefresh.request(this, budget.slowDisplay) }
        requestSurfaceRate()
        return budget
    }

    /** Tells the compositor how often the game's surface draws: the pacer's cap, or the display mode's rate. */
    internal fun requestSurfaceRate() {
        glView?.holder?.surface?.let { DisplayRefresh.request(this, it, powerBudget.slowDisplay, framePacer.cap) }
    }

    internal fun applySettings() {
        SettingsStore.save(this, settings)
        val budget = applyPowerBudget()
        val dualScreen = BuildConfig.DUAL_SCREEN && settings.portraitDualScreen
        val viewW = glView?.width ?: 0
        val viewH = glView?.height ?: 0
        glView?.queueEvent {
            RenderingNative.setInterpolation(settings.interpolation && budget.interpolation)
            RenderingNative.setBirdsEyeCamera(BuildConfig.BIRDS_EYE_CAMERA && settings.birdsEyeCamera)
            HudNative.setHudEdges(true)
            DualScreenNative.setEnabled(dualScreen)
            DualScreenNative.setViewportHudScale(settings.portraitViewportHudScale / 100f)
            DualScreenNative.setTopInset(TopInset.px)
            val isLandscape = viewW > viewH
            HudNative.setHudScale((if (isLandscape) settings.landscapeHudScale else settings.portraitHudScale) / 100f)
            SoundNative.setMasterVolume(settings.masterVolume)
            LightingNative.setFancyLighting(settings.fancyLighting && budget.dynamicLighting)
            LightingNative.setDayNightCycle(settings.timeOfDay == TimeOfDay.CYCLE)
            SettingsNative.applyGameOptions(
                lighting = if (settings.timeOfDay.dusk) 1 else 0,
                explodingScores = if (settings.explodingScores) 1 else 0,
                maxFrameRate = if (settings.maxFrameRate) 1 else 0,
                showPlayerNames = if (settings.showPlayerNames) 1 else 0,
                textSpeed = settings.textSpeed,
                gamma = settings.gamma,
                sfxVol = settings.sfxVolume,
                cdVol = settings.musicVolume,
                do3dSound = if (BuildConfig.SOUND_3D && settings.do3dSound) 1 else 0,
                playMovie = if (settings.playIntroMovie) 1 else 0
            )
            if (viewW > 0 && viewH > 0) {
                updateViewWidth(viewW, viewH)
            }
        }
        applySpatialization()
        touchOverlay?.apply {
            visibility = if (settings.showTouchControls) View.VISIBLE else View.GONE
            overlayAlpha = (if (viewW > viewH) settings.landscapeTouchOpacity else settings.portraitTouchOpacity) / 100f
            controlsScale = (if (viewW > viewH) settings.landscapeTouchScale else settings.portraitTouchScale) / 100f
            modern8WayWalk = settings.modern8WayWalk
            portraitScheme = settings.portraitScheme
            landscapeScheme = settings.landscapeScheme
            dualScreenEnabled = dualScreen
        }
    }

    /** 3D sound in 5.1 for the system to spatialize when it can (headphones), otherwise in stereo. */
    private fun applySpatialization() {
        if (!BuildConfig.SOUND_3D) return
        val spatialized = settings.do3dSound && Spatialization.canSpatialize(this)
        glView?.queueEvent { Sound3dNative.setSpatialized(spatialized) }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean =
        gamepad.onKeyDown(keyCode, event) || super.onKeyDown(keyCode, event)

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean =
        gamepad.onKeyUp(keyCode) || super.onKeyUp(keyCode, event)

    override fun onGenericMotionEvent(event: MotionEvent): Boolean =
        gamepad.onMotion(event) || super.onGenericMotionEvent(event)

    override fun onPause() {
        super.onPause()
        ControlsNative.releaseAllKeys()
        GameNative.setPaused(true)
        glView?.onPause()
    }

    override fun onResume() {
        super.onResume()
        enableImmersiveFullscreen()
        if (!gameRunning) {
            findGameDataDir(this)?.let { launchGame(it) }
        }
        glView?.onResume()
        GameNative.setPaused(false)
    }

    override fun onDestroy() {
        if (isFinishing) {
            GameNative.shutdown()
        }
        super.onDestroy()
    }
}
