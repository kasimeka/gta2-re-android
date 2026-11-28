package com.gta2.android

import android.graphics.Color
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.view.Gravity
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import java.io.File
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class MainActivity : AppCompatActivity() {

    private lateinit var rootLayout: FrameLayout
    private var glView: GLSurfaceView? = null
    private var touchOverlay: TouchControlsOverlay? = null
    private val settings = GameSettings()
    private var gameRunning = false

    // Analog stick state for physical gamepads
    private var padUp = false
    private var padDown = false
    private var padLeft = false
    private var padRight = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings.load(this)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        enableImmersiveFullscreen()

        rootLayout = FrameLayout(this).apply {
            setBackgroundColor(Color.BLACK)
        }
        setContentView(rootLayout)

        val gameDir = findGameDataDir()
        if (gameDir != null) {
            launchGame(gameDir)
        } else {
            showSetupScreen()
        }
    }

    private fun enableImmersiveFullscreen() {
        WindowCompat.setDecorFitsSystemWindows(window, false)
        val controller = WindowInsetsControllerCompat(window, window.decorView)
        controller.hide(WindowInsetsCompat.Type.systemBars())
        controller.systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
    }

    private fun findGameDataDir(): File? {
        val candidates = listOf(
            File(filesDir, "gta2"),
            File(getExternalFilesDir(null), "gta2"),
            File("/sdcard/GTA2"),
            File("/sdcard/Download/GTA2")
        )
        return candidates.firstOrNull { dir ->
            File(dir, "data").isDirectory || File(dir, "DATA").isDirectory
        }
    }

    private fun showSetupScreen() {
        rootLayout.removeAllViews()
        val box = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(64, 48, 64, 48)
        }
        val title = TextView(this).apply {
            text = "GTA2 Native ARM64"
            textSize = 26f
            setTextColor(Color.rgb(255, 196, 40))
            gravity = Gravity.CENTER
        }
        val expectedPath = File(getExternalFilesDir(null), "gta2").absolutePath
        val info = TextView(this).apply {
            text = "Place your GTA2 'data/' folder inside:\n\n$expectedPath\nor\n/sdcard/GTA2\n\nThen tap Retry."
            textSize = 15f
            setTextColor(Color.LTGRAY)
            gravity = Gravity.CENTER
            setPadding(0, 24, 0, 32)
        }
        val retryBtn = Button(this).apply {
            text = "Retry Launch"
            setOnClickListener {
                findGameDataDir()?.let { launchGame(it) }
            }
        }
        box.addView(title)
        box.addView(info)
        box.addView(retryBtn)
        rootLayout.addView(box)
    }

    private fun launchGame(gameDir: File) {
        rootLayout.removeAllViews()
        val surfaceView = GLSurfaceView(this).apply {
            setEGLContextClientVersion(3)
            preserveEGLContextOnPause = true
            setRenderer(object : GLSurfaceView.Renderer {
                override fun onSurfaceCreated(gl: GL10?, config: EGLConfig?) {
                    NativeEngine.nativeSurfaceCreated()
                    if (!gameRunning) {
                        val rc = NativeEngine.nativeStart(gameDir.absolutePath)
                        gameRunning = (rc == 0)
                        if (gameRunning) {
                            applySettings()
                        }
                    }
                }

                override fun onSurfaceChanged(gl: GL10?, width: Int, height: Int) {
                    NativeEngine.nativeSurfaceChanged(width, height)
                    updateViewWidth(width, height)
                }

                override fun onDrawFrame(gl: GL10?) {
                    if (gameRunning) {
                        NativeEngine.nativeDrawFrame()
                    }
                }
            })
            renderMode = GLSurfaceView.RENDERMODE_CONTINUOUSLY
        }

        val overlay = TouchControlsOverlay(
            context = this,
            onKey = { dik, vk, down, ch -> NativeEngine.nativeSetKey(dik, vk, down, ch) },
            onModernStick = { dx, dy, active -> NativeEngine.nativeSetModernStick(dx, dy, active) },
            onOpenSettings = { openSettingsDialog(openManagerTab = false) }
        )

        glView = surfaceView
        touchOverlay = overlay
        NativeEngine.controlModeListener = { mode ->
            runOnUiThread { touchOverlay?.controlMode = mode }
        }
        NativeEngine.openManagerListener = {
            runOnUiThread { openSettingsDialog(openManagerTab = true) }
        }
        rootLayout.addView(surfaceView)
        rootLayout.addView(overlay)
    }

    private fun openSettingsDialog(openManagerTab: Boolean = false) {
        touchOverlay?.releaseAll()
        glView?.queueEvent {
            NativeEngine.nativeReleaseAllKeys()
            NativeEngine.nativeSetPaused(true)
        }
        SettingsDialog.show(
            this,
            settings,
            openManagerTab = openManagerTab,
            onDismiss = {
                glView?.queueEvent {
                    NativeEngine.nativeReleaseAllKeys()
                    NativeEngine.nativeSetPaused(false)
                }
            }
        ) {
            applySettings()
        }
    }

    private fun updateViewWidth(surfaceW: Int, surfaceH: Int) {
        if (!gameRunning) return
        val refW = if (settings.widescreen && surfaceH > 0) {
            ((480.0 * surfaceW / surfaceH).toInt()).coerceIn(640, 1280) and 1.inv()
        } else {
            640
        }
        NativeEngine.nativeSetViewWidth(refW)
    }

    private fun applySettings() {
        settings.save(this)
        val viewW = glView?.width ?: 0
        val viewH = glView?.height ?: 0
        glView?.queueEvent {
            NativeEngine.nativeSetCamera(if (settings.modernCamera) 1 else 0, settings.cameraBias)
            NativeEngine.nativeSetInterpolation(settings.interpolation)
            NativeEngine.nativeSetHudEdges(settings.hudEdges)
            NativeEngine.nativeSetHudScale(settings.hudScale / 100f)
            NativeEngine.nativeSetMasterVolume(settings.masterVolume)
            NativeEngine.nativeApplyManagerSettings(
                lighting = if (settings.duskLighting) 1 else 0,
                explodingScores = if (settings.explodingScores) 1 else 0,
                maxFrameRate = if (settings.maxFrameRate) 1 else 0,
                showPlayerNames = if (settings.showPlayerNames) 1 else 0,
                textSpeed = settings.textSpeed,
                gamma = settings.gamma,
                sfxVol = settings.sfxVolume,
                cdVol = settings.musicVolume,
                do3dSound = if (settings.do3dSound) 1 else 0,
                playMovie = if (settings.playIntroMovie) 1 else 0
            )
            if (viewW > 0 && viewH > 0) {
                updateViewWidth(viewW, viewH)
            }
        }
        touchOverlay?.apply {
            visibility = if (settings.showTouchControls) View.VISIBLE else View.GONE
            overlayAlpha = settings.touchOpacity / 100f
            controlsScale = settings.touchScale / 100f
            modern8WayWalk = settings.modern8WayWalk
        }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        val m = InputMapper.mapAndroidKey(keyCode) ?: return super.onKeyDown(keyCode, event)
        if (event.repeatCount == 0) {
            NativeEngine.nativeSetKey(m.dik, m.vk, true, m.ch)
        }
        return true
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        val m = InputMapper.mapAndroidKey(keyCode) ?: return super.onKeyUp(keyCode, event)
        NativeEngine.nativeSetKey(m.dik, m.vk, false, m.ch)
        return true
    }

    override fun onGenericMotionEvent(event: MotionEvent): Boolean {
        if ((event.source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK &&
            event.action == MotionEvent.ACTION_MOVE
        ) {
            val x = event.getAxisValue(MotionEvent.AXIS_X)
            val y = event.getAxisValue(MotionEvent.AXIS_Y)
            val hx = event.getAxisValue(MotionEvent.AXIS_HAT_X)
            val hy = event.getAxisValue(MotionEvent.AXIS_HAT_Y)
            val ax = if (kotlin.math.abs(hx) > 0.5f) hx else x
            val ay = if (kotlin.math.abs(hy) > 0.5f) hy else y

            val up = ay < -0.35f
            val down = ay > 0.35f
            val left = ax < -0.35f
            val right = ax > 0.35f
            if (up != padUp) { padUp = up; NativeEngine.nativeSetKey(InputMapper.DIK_UP, 0x26, up, 0) }
            if (down != padDown) { padDown = down; NativeEngine.nativeSetKey(InputMapper.DIK_DOWN, 0x28, down, 0) }
            if (left != padLeft) { padLeft = left; NativeEngine.nativeSetKey(InputMapper.DIK_LEFT, 0x25, left, 0) }
            if (right != padRight) { padRight = right; NativeEngine.nativeSetKey(InputMapper.DIK_RIGHT, 0x27, right, 0) }
            return true
        }
        return super.onGenericMotionEvent(event)
    }

    override fun onPause() {
        super.onPause()
        NativeEngine.nativeReleaseAllKeys()
        NativeEngine.nativeSetPaused(true)
        glView?.onPause()
    }

    override fun onResume() {
        super.onResume()
        enableImmersiveFullscreen()
        glView?.onResume()
        NativeEngine.nativeSetPaused(false)
    }

    override fun onDestroy() {
        NativeEngine.nativeShutdown()
        super.onDestroy()
    }
}
