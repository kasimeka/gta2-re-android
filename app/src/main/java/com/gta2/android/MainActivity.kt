package com.gta2.android

import android.content.Intent
import android.graphics.Color
import android.net.Uri
import android.opengl.GLSurfaceView
import android.os.Bundle
import android.provider.DocumentsContract
import android.text.InputType
import android.view.Gravity
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import java.io.BufferedInputStream
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.util.zip.ZipInputStream
import javax.microedition.khronos.egl.EGLConfig
import javax.microedition.khronos.opengles.GL10

class MainActivity : AppCompatActivity() {

    companion object {
        private const val DEFAULT_INSTALLER_URL = "https://gtamp.com/GTA2/gta2-installer.exe"
    }

    private lateinit var rootLayout: FrameLayout
    private var glView: GLSurfaceView? = null
    private var touchOverlay: TouchControlsOverlay? = null
    private var settings = GameSettings()
    private var gameRunning = false
    private var settingsDialogOpen = false
    private var setupInfoText: TextView? = null
    private var selectFolderBtn: Button? = null
    private var downloadBtn: Button? = null
    private var urlInput: EditText? = null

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
            importFromTreeUri(treeUri)
        }
    }

    // Analog stick state for physical gamepads
    private var padUp = false
    private var padDown = false
    private var padLeft = false
    private var padRight = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        SettingsStore.load(this).onSuccess { (loaded, _) -> settings = loaded }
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
            File(getExternalFilesDir(null), "gta2"),
            File(filesDir, "gta2")
        )
        return candidates.firstOrNull { dir ->
            listOf(File(dir, "data"), File(dir, "DATA")).any { d ->
                d.isDirectory && d.canRead() &&
                    (File(d, "e.gxt").canRead() || File(d, "E.GXT").canRead())
            }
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
            text = getString(R.string.setup_title)
            textSize = 26f
            setTextColor(Color.rgb(255, 196, 40))
            gravity = Gravity.CENTER
        }
        val info = TextView(this).apply {
            text = getString(R.string.setup_info)
            textSize = 15f
            setTextColor(Color.LTGRAY)
            gravity = Gravity.CENTER
            setPadding(0, 24, 0, 32)
        }
        setupInfoText = info
        val pickBtn = Button(this).apply {
            text = getString(R.string.setup_select_folder)
            setOnClickListener {
                pickFolderLauncher.launch(null)
            }
        }
        selectFolderBtn = pickBtn
        val retryBtn = Button(this).apply {
            text = getString(R.string.setup_retry)
            setOnClickListener {
                findGameDataDir()?.let { launchGame(it) }
            }
        }
        val downloadRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 16, 0, 0)
        }
        val urlEdit = EditText(this).apply {
            setText(DEFAULT_INSTALLER_URL)
            hint = getString(R.string.setup_url_hint)
            setTextColor(Color.WHITE)
            setHintTextColor(Color.GRAY)
            isSingleLine = true
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            importantForAutofill = View.IMPORTANT_FOR_AUTOFILL_NO
        }
        urlInput = urlEdit
        val dlBtn = Button(this).apply {
            text = getString(R.string.setup_download_unpack)
            setOnClickListener {
                val url = urlEdit.text?.toString()?.trim().orEmpty()
                if (!url.startsWith("http://") && !url.startsWith("https://")) {
                    setupInfoText?.text = getString(R.string.setup_invalid_url)
                } else {
                    downloadAndUnpackFromUrl(url)
                }
            }
        }
        downloadBtn = dlBtn
        downloadRow.addView(
            urlEdit,
            LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        )
        downloadRow.addView(dlBtn)

        box.addView(title)
        box.addView(info)
        box.addView(downloadRow)
        box.addView(pickBtn)
        box.addView(retryBtn)
        rootLayout.addView(box)
    }

    private fun downloadAndUnpackFromUrl(urlStr: String) {
        selectFolderBtn?.isEnabled = false
        downloadBtn?.isEnabled = false
        urlInput?.isEnabled = false
        setupInfoText?.text = getString(R.string.setup_downloading_unknown, 0)
        Thread {
            val dlFile = File(cacheDir, "gta2_installer.tmp")
            val exeFile = File(cacheDir, "GTA2.exe")
            try {
                // Download with automatic Range resume on transient drops
                var downloaded = 0L
                var totalBytes = -1L
                if (dlFile.exists()) dlFile.delete()

                var attempt = 0
                while (attempt < 5) {
                    attempt++
                    var conn: HttpURLConnection? = null
                    try {
                        conn = (URL(urlStr).openConnection() as HttpURLConnection).apply {
                            instanceFollowRedirects = true
                            connectTimeout = 20_000
                            readTimeout = 30_000
                            if (downloaded > 0L) {
                                setRequestProperty("Range", "bytes=$downloaded-")
                            }
                        }
                        val code = conn.responseCode
                        if (code == HttpURLConnection.HTTP_OK) {
                            downloaded = 0L
                            totalBytes = conn.contentLengthLong
                        } else if (code == HttpURLConnection.HTTP_PARTIAL) {
                            if (totalBytes <= 0L && conn.contentLengthLong > 0L) {
                                totalBytes = downloaded + conn.contentLengthLong
                            }
                        } else {
                            throw IllegalStateException("HTTP $code")
                        }

                        BufferedInputStream(conn.inputStream, 64 * 1024).use { input ->
                            FileOutputStream(dlFile, downloaded > 0L).use { output ->
                                val buf = ByteArray(64 * 1024)
                                var lastUi = 0L
                                while (true) {
                                    val n = input.read(buf)
                                    if (n < 0) break
                                    output.write(buf, 0, n)
                                    downloaded += n
                                    val now = System.currentTimeMillis()
                                    if (now - lastUi >= 250L) {
                                        lastUi = now
                                        val curKib = (downloaded / 1024L).toInt()
                                        val totKib = (totalBytes / 1024L).toInt()
                                        runOnUiThread {
                                            setupInfoText?.text = if (totKib > 0) {
                                                getString(R.string.setup_downloading, curKib, totKib)
                                            } else {
                                                getString(R.string.setup_downloading_unknown, curKib)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        break
                    } catch (e: Exception) {
                        if (attempt >= 5) throw e
                    } finally {
                        conn?.disconnect()
                    }
                }

                val targetGameDir = File(getExternalFilesDir(null), "gta2")
                targetGameDir.mkdirs()

                val magic = ByteArray(4)
                dlFile.inputStream().use { it.read(magic) }
                val isZip = magic[0] == 0x50.toByte() && magic[1] == 0x4B.toByte()

                var installerExeToUnpack: File? = null
                if (isZip) {
                    runOnUiThread { setupInfoText?.text = getString(R.string.setup_extracting_zip) }
                    ZipInputStream(BufferedInputStream(dlFile.inputStream(), 64 * 1024)).use { zis ->
                        val buf = ByteArray(64 * 1024)
                        while (true) {
                            val entry = zis.nextEntry ?: break
                            val name = entry.name.replace('\\', '/')
                            if (entry.isDirectory || name.contains("..")) continue
                            if (name.endsWith("GTA2.exe", ignoreCase = true) && !name.contains('/')) {
                                FileOutputStream(exeFile).use { out ->
                                    while (true) {
                                        val n = zis.read(buf)
                                        if (n < 0) break
                                        out.write(buf, 0, n)
                                    }
                                }
                                installerExeToUnpack = exeFile
                                break
                            }
                            val dataIdx = name.lowercase().indexOf("data/")
                            if (dataIdx >= 0) {
                                val rel = name.substring(dataIdx)
                                val outFile = File(targetGameDir, rel)
                                outFile.parentFile?.mkdirs()
                                FileOutputStream(outFile).use { out ->
                                    while (true) {
                                        val n = zis.read(buf)
                                        if (n < 0) break
                                        out.write(buf, 0, n)
                                    }
                                }
                            }
                        }
                    }
                    dlFile.delete()
                } else {
                    installerExeToUnpack = dlFile
                }

                if (installerExeToUnpack != null) {
                    runOnUiThread { setupInfoText?.text = getString(R.string.setup_unpacking_installer) }
                    val count = if (NsisUnpacker.isNsisInstaller(installerExeToUnpack)) {
                        NsisUnpacker.unpack(installerExeToUnpack, targetGameDir) { n ->
                            runOnUiThread {
                                setupInfoText?.text = resources.getQuantityString(R.plurals.setup_importing, n, n)
                            }
                        }.getOrDefault(-1)
                    } else {
                        NativeEngine.nativeUnpackInstaller(
                            installerExeToUnpack.absolutePath,
                            targetGameDir.absolutePath
                        )
                    }
                    installerExeToUnpack.delete()
                    if (count <= 0) {
                        throw IllegalStateException("Unpack returned $count")
                    }
                }

                runOnUiThread {
                    selectFolderBtn?.isEnabled = true
                    downloadBtn?.isEnabled = true
                    urlInput?.isEnabled = true
                    findGameDataDir()?.let { launchGame(it) }
                        ?: run { setupInfoText?.text = getString(R.string.setup_no_data) }
                }
            } catch (e: Exception) {
                dlFile.delete()
                exeFile.delete()
                runOnUiThread {
                    setupInfoText?.text = getString(R.string.setup_download_failed, e.message ?: "")
                    selectFolderBtn?.isEnabled = true
                    downloadBtn?.isEnabled = true
                    urlInput?.isEnabled = true
                }
            }
        }.start()
    }

    private fun importFromTreeUri(treeUri: Uri) {
        selectFolderBtn?.isEnabled = false
        setupInfoText?.text = getString(R.string.setup_scanning)
        Thread {
            try {
                val rootDocId = DocumentsContract.getTreeDocumentId(treeUri)
                val childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, rootDocId)
                var dataDocId: String? = null
                var hasGmpOrSty = false

                val projection = arrayOf(
                    DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                    DocumentsContract.Document.COLUMN_MIME_TYPE
                )
                contentResolver.query(childrenUri, projection, null, null, null)?.use { cursor ->
                    while (cursor.moveToNext()) {
                        val id = cursor.getString(0)
                        val name = cursor.getString(1) ?: ""
                        val mime = cursor.getString(2) ?: ""
                        if (mime == DocumentsContract.Document.MIME_TYPE_DIR && name.equals("data", ignoreCase = true)) {
                            dataDocId = id
                            break
                        }
                        if (name.endsWith(".gmp", ignoreCase = true) || name.endsWith(".sty", ignoreCase = true)) {
                            hasGmpOrSty = true
                        }
                    }
                }

                val sourceDocId = dataDocId ?: if (hasGmpOrSty) rootDocId else null
                if (sourceDocId == null) {
                    runOnUiThread {
                        setupInfoText?.text = getString(R.string.setup_no_data)
                        selectFolderBtn?.isEnabled = true
                    }
                    return@Thread
                }

                val targetDataDir = File(getExternalFilesDir(null), "gta2/data")
                targetDataDir.mkdirs()
                var copied = 0

                fun copyDir(docId: String, destDir: File) {
                    destDir.mkdirs()
                    val uri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, docId)
                    contentResolver.query(uri, projection, null, null, null)?.use { cursor ->
                        while (cursor.moveToNext()) {
                            val childId = cursor.getString(0)
                            val name = cursor.getString(1) ?: continue
                            val mime = cursor.getString(2) ?: ""
                            if (mime == DocumentsContract.Document.MIME_TYPE_DIR) {
                                copyDir(childId, File(destDir, name))
                            } else {
                                val docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, childId)
                                val outFile = File(destDir, name)
                                contentResolver.openInputStream(docUri)?.use { input ->
                                    outFile.outputStream().use { output ->
                                        input.copyTo(output)
                                    }
                                }
                                copied++
                                if (copied % 10 == 0) {
                                    val count = copied
                                    runOnUiThread {
                                        setupInfoText?.text = resources.getQuantityString(R.plurals.setup_importing, count, count)
                                    }
                                }
                            }
                        }
                    }
                }

                copyDir(sourceDocId, targetDataDir)
                runOnUiThread {
                    selectFolderBtn?.isEnabled = true
                    findGameDataDir()?.let { launchGame(it) }
                        ?: run { setupInfoText?.text = resources.getQuantityString(R.plurals.setup_import_incomplete, copied, copied) }
                }
            } catch (e: Exception) {
                runOnUiThread {
                    setupInfoText?.text = getString(R.string.setup_import_failed, e.message ?: "")
                    selectFolderBtn?.isEnabled = true
                }
            }
        }.start()
    }

    private fun launchGame(gameDir: File) {
        File(gameDir, "player").mkdirs()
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
        NativeEngine.openGameSettingsListener = {
            runOnUiThread { openSettingsDialog(openManagerTab = true) }
        }
        rootLayout.addView(surfaceView)
        rootLayout.addView(overlay)
    }

    private fun openSettingsDialog(openManagerTab: Boolean = false) {
        if (settingsDialogOpen) return
        settingsDialogOpen = true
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
                settingsDialogOpen = false
                glView?.queueEvent {
                    NativeEngine.nativeReleaseAllKeys()
                    NativeEngine.nativeSetPaused(false)
                }
            }
        ) {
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
        NativeEngine.nativeSetCamera(if (settings.modernCamera) 1 else 0, zoomScale)
        NativeEngine.nativeSetHudScale((if (isLandscape) settings.landscapeHudScale else settings.portraitHudScale) / 100f)
        touchOverlay?.controlsScale = (if (isLandscape) settings.landscapeTouchScale else settings.portraitTouchScale) / 100f
        NativeEngine.nativeSetViewWidth(refW)
    }

    internal fun applySettings() {
        SettingsStore.save(this, settings)
        val viewW = glView?.width ?: 0
        val viewH = glView?.height ?: 0
        glView?.queueEvent {
            NativeEngine.nativeSetCamera(if (settings.modernCamera) 1 else 0, settings.cameraBias)
            NativeEngine.nativeSetInterpolation(settings.interpolation)
            NativeEngine.nativeSetHudEdges(true)
            NativeEngine.nativeSetDualScreen(settings.portraitDualScreen)
            if (settings.portraitScheme == ControlScheme.COMPACT) {
                NativeEngine.nativeSetDualScreenLayout(DualScreenLayout.COMPACT_TOP, DualScreenLayout.COMPACT_TOP)
            } else {
                NativeEngine.nativeSetDualScreenLayout(DualScreenLayout.CLASSIC_LEFT, DualScreenLayout.CLASSIC_RIGHT)
            }
            NativeEngine.nativeSetViewportHudScale(settings.portraitViewportHudScale / 100f)
            val isLandscape = viewW > viewH
            NativeEngine.nativeSetHudScale((if (isLandscape) settings.landscapeHudScale else settings.portraitHudScale) / 100f)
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
                playMovie = if (settings.playIntroMovie) 1 else 0,
                fancyLighting = if (settings.fancyLighting) 1 else 0,
                dayNightCycle = if (settings.dayNightCycle) 1 else 0
            )
            if (viewW > 0 && viewH > 0) {
                updateViewWidth(viewW, viewH)
            }
        }
        touchOverlay?.apply {
            visibility = if (settings.showTouchControls) View.VISIBLE else View.GONE
            overlayAlpha = (if (viewW > viewH) settings.landscapeTouchOpacity else settings.portraitTouchOpacity) / 100f
            controlsScale = (if (viewW > viewH) settings.landscapeTouchScale else settings.portraitTouchScale) / 100f
            modern8WayWalk = settings.modern8WayWalk
            portraitScheme = settings.portraitScheme
            landscapeScheme = settings.landscapeScheme
            dualScreenEnabled = settings.portraitDualScreen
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
        if (!gameRunning) {
            findGameDataDir()?.let { launchGame(it) }
        }
        glView?.onResume()
        NativeEngine.nativeSetPaused(false)
    }

    override fun onDestroy() {
        if (isFinishing) {
            NativeEngine.nativeShutdown()
        }
        super.onDestroy()
    }
}
