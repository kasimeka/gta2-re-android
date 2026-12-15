package com.gta2.android.port.game

import android.content.Intent
import android.graphics.Color
import android.os.Build
import android.os.Bundle
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import android.view.View
import android.view.WindowManager
import android.widget.FrameLayout
import androidx.appcompat.app.AppCompatActivity
import androidx.core.graphics.drawable.toDrawable
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import com.gta2.android.common.Feature
import com.gta2.android.common.SurfaceSize
import com.gta2.android.common.mediaFolderOf
import com.gta2.android.features.dualscreen.DualScreen
import com.gta2.android.features.interpolation.Interpolation
import com.gta2.android.features.sound3d.Sound3d
import com.gta2.android.mods.Mods
import com.gta2.android.port.controls.ControlMode
import com.gta2.android.port.controls.Controls
import com.gta2.android.port.controls.GameStyle
import com.gta2.android.port.controls.GamepadInput
import com.gta2.android.port.controls.TextEntryInput
import com.gta2.android.port.controls.TouchControlsOverlay
import com.gta2.android.port.gamedataimport.FolderPicker
import com.gta2.android.port.gamedataimport.GameDataSwapDialog
import com.gta2.android.port.gamedataimport.commitPendingImports
import com.gta2.android.port.gamedataimport.findGameDataDir
import com.gta2.android.port.gamedataimport.showFirstRunImport
import com.gta2.android.port.hud.Hud
import com.gta2.android.port.power.PowerBudget
import com.gta2.android.port.power.PowerSaving
import com.gta2.android.port.rendering.FrameCap
import com.gta2.android.port.rendering.Rendering
import com.gta2.android.port.settings.GameSettings
import com.gta2.android.port.settings.Settings
import com.gta2.android.port.settings.SettingsDialog
import com.gta2.android.port.settings.SettingsStore
import com.gta2.android.port.sound.Sound
import java.io.File
import kotlin.system.exitProcess

/** Whether the engine runs yet. */
private enum class Engine {
    STARTING,
    RUNNING,
    FAILED,
}

private enum class SettingsDialogState {
    CLOSED,
    OPEN,
}

/** The activity's state; UI thread only. */
private sealed interface Session {
    /** No game data yet: the import screen shows. */
    data object NoGame : Session

    data class Game(
        val surface: SurfaceView,
        val overlay: TouchControlsOverlay,
        val engine: Engine,
        val settingsDialog: SettingsDialogState,
    ) : Session
}

class MainActivity : AppCompatActivity() {

    private lateinit var rootLayout: FrameLayout
    private var session: Session = Session.NoGame
    private var settings = GameSettings()
    private val settingsFile: File by lazy { SettingsStore.fileIn(this) }
    private val gamepad = GamepadInput()
    private lateinit var powerSavingTracking: AutoCloseable
    private lateinit var spatializationTracking: AutoCloseable

    // What the battery allows now (power slice), and what the screen shown needs (GameScreen); the frame cap is the
    // tighter of the two. Read on the game's thread.
    @Volatile internal var powerBudget = PowerBudget.FULL

    @Volatile internal var screenCap: FrameCap = FrameCap.Uncapped
    private val folderPicker = FolderPicker(this)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        SettingsStore.load(settingsFile, Mods.ALL).onSuccess { settings = it.settings.normalised() }
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        enableImmersiveFullscreen()
        refreshPowerBudget()
        powerSavingTracking = PowerSaving.track(this) { if (engineRunning()) applySettings() else refreshPowerBudget() }

        rootLayout =
            FrameLayout(this).apply {
                setBackgroundColor(Color.BLACK)
            }
        setContentView(rootLayout)
        DualScreen.trackTopInset(rootLayout, GameThread::post)
        spatializationTracking = Sound3d.track(this) { if (engineRunning()) applySpatialization() }

        commitPendingImports(this)
        val gameDir = findGameDataDir(this)
        if (gameDir != null) {
            launchGame(gameDir)
        } else {
            showFirstRunImport(this, rootLayout, folderPicker, ::launchFoundGame)
        }
    }

    private fun launchFoundGame() {
        when (session) {
            Session.NoGame -> findGameDataDir(this)?.let(::launchGame)
            is Session.Game -> Unit
        }
    }

    /** Ends the game, so nothing reads the game data, and starts the app again; that start moves the new data in. */
    private fun restartWithNewGameData() {
        GameNative.shutdown()
        startActivity(Intent.makeRestartActivityTask(componentName))
        exitProcess(0)
    }

    private fun enableImmersiveFullscreen() {
        // Draw under the camera cutout even while the status bar shows (the system keyboard brings it back);
        // by default that strip is left to the window background, a white band over the game.
        window.attributes =
            window.attributes.apply {
                layoutInDisplayCutoutMode =
                    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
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
        @Suppress("DEPRECATION") // still colours the bar below API 35, where edge-to-edge is not enforced
        window.statusBarColor = Color.BLACK
        controller.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
    }

    /**
     * With the status bar hidden while the keyboard is up, HyperOS draws its own light "fake" status bar over the top
     * of the game. Showing the real one (transparent over the game's black, light icons) while typing avoids it.
     */
    private fun showStatusBarForTyping() {
        WindowInsetsControllerCompat(window, window.decorView).show(WindowInsetsCompat.Type.statusBars())
    }

    internal fun engineRunning(): Boolean =
        when (val s = session) {
            Session.NoGame -> false
            is Session.Game -> s.engine == Engine.RUNNING
        }

    private fun updateGame(change: (Session.Game) -> Session.Game) {
        session =
            when (val s = session) {
                Session.NoGame -> error("no game launched")
                is Session.Game -> change(s)
            }
    }

    /** The surface's size once laid out, while the engine runs (the view is set up only then). */
    private fun runningSurfaceSize(): SurfaceSize? =
        when (val s = session) {
            Session.NoGame -> null
            is Session.Game ->
                when (s.engine) {
                    Engine.RUNNING -> SurfaceSize.of(s.surface.width, s.surface.height)
                    Engine.STARTING,
                    Engine.FAILED -> null
                }
        }

    /** The media folder, with the game's saves folder in it. */
    private fun mediaFolderWithSaves(): File =
        mediaFolderOf(this).also {
            val saves = File(it, SAVES_DIR_NAME)
            check(saves.isDirectory || saves.mkdirs()) { "could not create $saves" }
        }

    private fun launchGame(gameDir: File) {
        val mediaDir = mediaFolderWithSaves()
        rootLayout.removeAllViews()
        val surfaceView = SurfaceView(this)
        surfaceView.holder.addCallback(
            object : SurfaceHolder.Callback {
                override fun surfaceCreated(holder: SurfaceHolder) = GameNative.surfaceCreated(holder.surface)

                override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                    GameNative.surfaceChanged(width, height)
                    if (engineRunning()) {
                        SurfaceSize.of(width, height)?.let { size ->
                            val view = viewFor(settings, size)
                            GameThread.post { applyView(view) }
                        }
                    }
                    applyFrameCap()
                }

                override fun surfaceDestroyed(holder: SurfaceHolder) = GameNative.surfaceDestroyed()
            }
        )
        GameNative.engineStartedListener = { start ->
            runOnUiThread {
                val engine =
                    when (start) {
                        EngineStart.RUNNING -> Engine.RUNNING
                        EngineStart.NO_GAME_DIR,
                        EngineStart.GAME_EXITED_EARLY -> Engine.FAILED
                    }
                updateGame { it.copy(engine = engine) }
                if (engine == Engine.RUNNING) applySettings()
            }
        }
        GameNative.screenListener = { screen ->
            screenCap = screen.cap
            applyFrameCap()
        }

        val overlay = newOverlay()

        session = Session.Game(surfaceView, overlay, Engine.STARTING, SettingsDialogState.CLOSED)
        GameStyle.loadAsync(gameDir) { style -> runOnUiThread { overlay.gameStyle = style } }
        // Typed text goes to the game as key taps; the overlay shows its menu buttons meanwhile.
        val textInput = TextEntryInput(this)
        Controls.controlModeListener = { mode ->
            runOnUiThread {
                overlay.onControlMode(mode)
                when (mode) {
                    ControlMode.TEXT_ENTRY -> {
                        textInput.show()
                        showStatusBarForTyping()
                    }
                    ControlMode.MENU,
                    ControlMode.ON_FOOT,
                    ControlMode.IN_CAR -> {
                        textInput.hide()
                        enableImmersiveFullscreen()
                    }
                }
            }
        }
        DualScreen.hudContentListener = overlay.hudContentListener
        Settings.openGameSettingsListener = {
            runOnUiThread { openSettingsDialog(SettingsDialog.Tab.GAME) }
        }
        rootLayout.addView(surfaceView)
        rootLayout.addView(overlay)
        val scoreboard = Mods.ALL.firstNotNullOfOrNull { it.scoreboardOverlay(this) }
        scoreboardOverlay = scoreboard
        scoreboard?.overlayView?.let { rootLayout.addView(it) }
        if (scoreboard != null) {
            scoreboard.setOnActiveChanged { active ->
                if (inMultiplayerGame != active) {
                    inMultiplayerGame = active
                    applySettings()
                }
            }
        }
        // The game's renderer draws the controls; the overlay hands it their look on the GL thread.
        overlay.onGameThread = GameThread::post
        rootLayout.addView(textInput, FrameLayout.LayoutParams(1, 1))
        GameNative.start(gameDir.absolutePath, mediaDir.absolutePath, this)
    }

    private fun openSettingsDialog(tab: SettingsDialog.Tab) {
        val game =
            when (val s = session) {
                Session.NoGame -> return
                is Session.Game -> s
            }
        when (game.settingsDialog) {
            SettingsDialogState.OPEN -> return
            SettingsDialogState.CLOSED -> session = game.copy(settingsDialog = SettingsDialogState.OPEN)
        }
        game.overlay.releaseAll()
        GameThread.post {
            Controls.releaseAllKeys()
            GameNative.pauseForOverlay()
        }
        SettingsDialog.show(
            this,
            settings,
            Mods.ALL,
            initialTab = tab,
            SettingsDialog.Actions(
                onApply = { updated ->
                    settings = updated.normalised()
                    applySettings()
                },
                onChangeGameData = { GameDataSwapDialog.show(this, folderPicker, ::restartWithNewGameData) },
                onDismiss = {
                    updateGame { it.copy(settingsDialog = SettingsDialogState.CLOSED) }
                    GameThread.post {
                        Controls.releaseAllKeys()
                        GameNative.resume()
                    }
                },
            ),
        )
    }

    /** Works out what the battery allows (the power slice) and applies its frame cap. */
    private fun refreshPowerBudget(): PowerBudget {
        val budget = PowerSaving.budgetFor(settings.powerSaving, PowerSaving.batterySaver(this))
        powerBudget = budget
        applyFrameCap()
        return budget
    }

    /**
     * The frame cap, the tighter of the power budget and what the screen shown needs, as Swappy's swap interval; Swappy
     * picks the display mode and the surface's frame rate from it. Any thread.
     */
    internal fun applyFrameCap() {
        when (val cap = powerBudget.frameCap.tighter(screenCap)) {
            FrameCap.Uncapped -> GameNative.setFrameCapUncapped()
            is FrameCap.Fps -> GameNative.setFrameCapFps(cap.fps)
        }
    }

    internal fun applySettings() {
        val s = settings
        SettingsStore.save(settingsFile, s, Mods.ALL)
        val config = nativeConfig(s, refreshPowerBudget(), Feature.BUILT, Mods.ALL, runningSurfaceSize())
        GameThread.post { applyNative(config) }
        applySpatialization()
        val mpAction = s.mods.let { mods -> Mods.ALL.firstNotNullOfOrNull { mods.menuAction(it) } }
        when (val game = session) {
            Session.NoGame -> Unit
            is Session.Game ->
                game.overlay.apply {
                    visibility = if (s.showTouchControls) View.VISIBLE else View.GONE
                    configure(
                        overlayConfig(
                            s,
                            Feature.BUILT,
                            showMultiplayerButton = mpAction != null,
                            inMultiplayerGame = inMultiplayerGame,
                        )
                    )
                }
        }
    }

    /** On the game's thread. */
    private fun applyNative(config: NativeConfig) {
        Interpolation.setEnabled(config.interpolation)
        DualScreen.setEnabled(config.dualScreen)
        DualScreen.setViewportHudScale(config.viewportHudScale)
        Sound.setMasterVolume(config.masterVolume)
        Settings.applyGameOptions(config.options)
        config.mods.forEach { it() }
        config.view?.let(::applyView)
    }

    /** On the game's thread. */
    internal fun applyView(view: ViewConfig) {
        Rendering.setCameraZoom(view.zoom)
        Hud.setHudScale(view.hudScale)
        Rendering.setViewWidth(view.refWidth)
    }

    /** 3D sound in 5.1 for the system to spatialize when it can (headphones), otherwise in stereo. */
    private fun applySpatialization() {
        val spatialized = settings.do3dSound && Sound3d.canSpatialize(this)
        GameThread.post { Sound3d.setSpatialized(spatialized) }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean =
        gamepad.onKeyDown(keyCode, event) || super.onKeyDown(keyCode, event)

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean =
        gamepad.onKeyUp(keyCode) || super.onKeyUp(keyCode, event)

    override fun onGenericMotionEvent(event: MotionEvent): Boolean =
        gamepad.onMotion(event) || super.onGenericMotionEvent(event)

    private var inMultiplayerGame = false
    private var scoreboardOverlay: com.gta2.android.port.settings.ModSlice.ScoreboardOverlay? = null

    private fun newOverlay(): TouchControlsOverlay =
        TouchControlsOverlay(
                context = this,
                onOpenSettings = { openSettingsDialog(SettingsDialog.Tab.DISPLAY) },
                onOpenMultiplayer = {
                    val action = Mods.ALL.firstNotNullOfOrNull { settings.mods.menuAction(it) }
                    action?.invoke(this)
                },
                onToggleMultiplayerOverlay = { scoreboardOverlay?.toggle() },
                onGameViewBottom = { px -> scoreboardOverlay?.setGameViewBottom(px) },
            )
            .apply {
                val tapSlopPx = TAP_SLOP_DP * resources.displayMetrics.density
                spareTouches = Mods.ALL.firstNotNullOfOrNull { it.spareTouches(tapSlopPx) }
            }

    override fun onPause() {
        super.onPause()
        GameThread.post {
            Controls.releaseAllKeys()
            GameNative.pauseForBackground()
        }
    }

    override fun onResume() {
        super.onResume()
        enableImmersiveFullscreen()
        when (session) {
            Session.NoGame -> launchFoundGame()
            is Session.Game -> Unit
        }
        GameThread.post { GameNative.resume() }
    }

    override fun onDestroy() {
        spatializationTracking.close()
        powerSavingTracking.close()
        if (isFinishing) {
            GameNative.shutdown()
        }
        super.onDestroy()
    }
}

// The game's saves folder (its player\), under the media folder.
private const val SAVES_DIR_NAME = "player"

// How far a finger may wander and still tap the pause map (density-independent pixels).
private const val TAP_SLOP_DP = 12f
