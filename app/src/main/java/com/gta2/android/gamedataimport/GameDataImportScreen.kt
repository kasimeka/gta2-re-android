package com.gta2.android.gamedataimport

import android.content.Context
import android.graphics.Color
import android.net.Uri
import android.provider.DocumentsContract
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import com.gta2.android.R
import java.io.BufferedInputStream
import java.io.File
import java.io.FileOutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.util.zip.ZipInputStream

private const val DEFAULT_INSTALLER_URL = "https://gtamp.com/GTA2/gta2-installer.exe"
// Connections tried per download, resuming where the last one dropped.
private const val MAX_DOWNLOAD_ATTEMPTS = 5
// Folder levels copied below the picked data folder; GTA2's own data nests one level (data/audio).
private const val MAX_COPY_DEPTH = 8

/** The game folder holding GTA2's data, if a previous import or copy already put it in place. */
fun findGameDataDir(context: Context): File? {
    val candidates = listOf(
        File(context.getExternalFilesDir(null), "gta2"),
        File(context.filesDir, "gta2")
    )
    return candidates.firstOrNull { dir ->
        listOf(File(dir, "data"), File(dir, "DATA")).any { d ->
            d.isDirectory && d.canRead() &&
                (File(d, "e.gxt").canRead() || File(d, "E.GXT").canRead())
        }
    }
}

/**
 * First-run screen: download and unpack the installer, or copy a data folder the user picks. Calls
 * [onGameDataReady] once [findGameDataDir] finds the game data.
 */
class GameDataImportScreen(
    private val activity: AppCompatActivity,
    private val root: FrameLayout,
    private val pickFolder: () -> Unit,
    private val onGameDataReady: (File) -> Unit
) {
    private var setupInfoText: TextView? = null
    private var selectFolderBtn: Button? = null
    private var downloadBtn: Button? = null
    private var urlInput: EditText? = null

    fun show() {
        root.removeAllViews()
        val box = LinearLayout(activity).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(64, 48, 64, 48)
        }
        val title = TextView(activity).apply {
            text = activity.getString(R.string.setup_title)
            textSize = 26f
            setTextColor(Color.rgb(255, 196, 40))
            gravity = Gravity.CENTER
        }
        val info = TextView(activity).apply {
            text = activity.getString(R.string.setup_info)
            textSize = 15f
            setTextColor(Color.LTGRAY)
            gravity = Gravity.CENTER
            setPadding(0, 24, 0, 32)
        }
        setupInfoText = info
        val pickBtn = Button(activity).apply {
            text = activity.getString(R.string.setup_select_folder)
            setOnClickListener {
                pickFolder()
            }
        }
        selectFolderBtn = pickBtn
        val retryBtn = Button(activity).apply {
            text = activity.getString(R.string.setup_retry)
            setOnClickListener {
                findGameDataDir(activity)?.let(onGameDataReady)
            }
        }
        val downloadRow = LinearLayout(activity).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 16, 0, 0)
        }
        val urlEdit = EditText(activity).apply {
            setText(DEFAULT_INSTALLER_URL)
            hint = activity.getString(R.string.setup_url_hint)
            setTextColor(Color.WHITE)
            setHintTextColor(Color.GRAY)
            isSingleLine = true
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            importantForAutofill = View.IMPORTANT_FOR_AUTOFILL_NO
        }
        urlInput = urlEdit
        val dlBtn = Button(activity).apply {
            text = activity.getString(R.string.setup_download_unpack)
            setOnClickListener {
                val url = urlEdit.text?.toString()?.trim().orEmpty()
                if (!url.startsWith("http://") && !url.startsWith("https://")) {
                    setupInfoText?.text = activity.getString(R.string.setup_invalid_url)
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
        root.addView(box)
    }

    private fun downloadAndUnpackFromUrl(urlStr: String) {
        selectFolderBtn?.isEnabled = false
        downloadBtn?.isEnabled = false
        urlInput?.isEnabled = false
        setupInfoText?.text = activity.getString(R.string.setup_downloading_unknown, 0)
        Thread {
            val dlFile = File(activity.cacheDir, "gta2_installer.tmp")
            val exeFile = File(activity.cacheDir, "GTA2.exe")
            try {
                // Download with automatic Range resume on transient drops
                var downloaded = 0L
                var totalBytes = -1L
                if (dlFile.exists()) dlFile.delete()

                var attempt = 0
                while (attempt < MAX_DOWNLOAD_ATTEMPTS) {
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
                                        activity.runOnUiThread {
                                            setupInfoText?.text = if (totKib > 0) {
                                                activity.getString(R.string.setup_downloading, curKib, totKib)
                                            } else {
                                                activity.getString(R.string.setup_downloading_unknown, curKib)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        break
                    } catch (e: Exception) {
                        if (attempt >= MAX_DOWNLOAD_ATTEMPTS) throw e
                    } finally {
                        conn?.disconnect()
                    }
                }

                val targetGameDir = File(activity.getExternalFilesDir(null), "gta2")
                targetGameDir.mkdirs()

                val magic = ByteArray(4)
                dlFile.inputStream().use { it.read(magic) }
                val isZip = magic[0] == 0x50.toByte() && magic[1] == 0x4B.toByte()

                var installerExeToUnpack: File? = null
                if (isZip) {
                    activity.runOnUiThread { setupInfoText?.text = activity.getString(R.string.setup_extracting_zip) }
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
                    activity.runOnUiThread { setupInfoText?.text = activity.getString(R.string.setup_unpacking_installer) }
                    val unpacked = if (NsisUnpacker.isNsisInstaller(installerExeToUnpack)) {
                        NsisUnpacker.unpack(installerExeToUnpack, targetGameDir) { n ->
                            activity.runOnUiThread {
                                setupInfoText?.text = activity.resources.getQuantityString(R.plurals.setup_importing, n, n)
                            }
                        }
                    } else {
                        GameDataImportNative.unpackInstaller(installerExeToUnpack, targetGameDir)
                    }
                    installerExeToUnpack.delete()
                    check(unpacked.getOrThrow() > 0) { "the installer held no game data" }
                }

                activity.runOnUiThread {
                    selectFolderBtn?.isEnabled = true
                    downloadBtn?.isEnabled = true
                    urlInput?.isEnabled = true
                    findGameDataDir(activity)?.let(onGameDataReady)
                        ?: run { setupInfoText?.text = activity.getString(R.string.setup_no_data) }
                }
            } catch (e: Exception) {
                dlFile.delete()
                exeFile.delete()
                activity.runOnUiThread {
                    setupInfoText?.text = activity.getString(R.string.setup_download_failed, e.message ?: "")
                    selectFolderBtn?.isEnabled = true
                    downloadBtn?.isEnabled = true
                    urlInput?.isEnabled = true
                }
            }
        }.start()
    }

    fun importFromTreeUri(treeUri: Uri) {
        selectFolderBtn?.isEnabled = false
        setupInfoText?.text = activity.getString(R.string.setup_scanning)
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
                activity.contentResolver.query(childrenUri, projection, null, null, null)?.use { cursor ->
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
                    activity.runOnUiThread {
                        setupInfoText?.text = activity.getString(R.string.setup_no_data)
                        selectFolderBtn?.isEnabled = true
                    }
                    return@Thread
                }

                val targetDataDir = File(activity.getExternalFilesDir(null), "gta2/data")
                targetDataDir.mkdirs()
                var copied = 0

                fun copyDir(docId: String, destDir: File, depth: Int) {
                    check(depth <= MAX_COPY_DEPTH) { "folders nested deeper than $MAX_COPY_DEPTH levels" }
                    destDir.mkdirs()
                    val uri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, docId)
                    activity.contentResolver.query(uri, projection, null, null, null)?.use { cursor ->
                        while (cursor.moveToNext()) {
                            val childId = cursor.getString(0)
                            val name = cursor.getString(1) ?: continue
                            val mime = cursor.getString(2) ?: ""
                            if (mime == DocumentsContract.Document.MIME_TYPE_DIR) {
                                copyDir(childId, File(destDir, name), depth + 1)
                            } else {
                                val docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, childId)
                                val outFile = File(destDir, name)
                                activity.contentResolver.openInputStream(docUri)?.use { input ->
                                    outFile.outputStream().use { output ->
                                        input.copyTo(output)
                                    }
                                }
                                copied++
                                if (copied % 10 == 0) {
                                    val count = copied
                                    activity.runOnUiThread {
                                        setupInfoText?.text = activity.resources.getQuantityString(R.plurals.setup_importing, count, count)
                                    }
                                }
                            }
                        }
                    }
                }

                copyDir(sourceDocId, targetDataDir, 0)
                activity.runOnUiThread {
                    selectFolderBtn?.isEnabled = true
                    findGameDataDir(activity)?.let(onGameDataReady)
                        ?: run { setupInfoText?.text = activity.resources.getQuantityString(R.plurals.setup_import_incomplete, copied, copied) }
                }
            } catch (e: Exception) {
                activity.runOnUiThread {
                    setupInfoText?.text = activity.getString(R.string.setup_import_failed, e.message ?: "")
                    selectFolderBtn?.isEnabled = true
                }
            }
        }.start()
    }
}
