package com.gta2.android.gamedataimport

import android.app.Activity
import android.content.ContentResolver
import android.content.Context
import android.database.Cursor
import android.graphics.Color
import android.net.Uri
import android.os.SystemClock
import android.provider.DocumentsContract
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import com.gta2.android.R
import java.io.BufferedInputStream
import java.io.File
import java.io.FileOutputStream
import java.io.FilterOutputStream
import java.io.IOException
import java.io.OutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.util.zip.ZipInputStream

private const val DEFAULT_INSTALLER_URL = "https://gtamp.com/GTA2/gta2-installer.exe"
private const val GAME_DIR_NAME = "gta2"
private const val DATA_DIR_NAME = "data"
private const val DOWNLOAD_FILE_NAME = "gta2_installer.tmp"
private const val INSTALLER_FILE_NAME = "GTA2.exe"
// Connections tried per download, each resuming where the last one dropped.
private const val MAX_DOWNLOAD_ATTEMPTS = 5
private val RETRY_ATTEMPTS = 2..MAX_DOWNLOAD_ATTEMPTS
// Folder levels copied below the picked data folder; GTA2's own data nests one level (data/audio).
private const val MAX_COPY_DEPTH = 8
private const val COPY_BUFFER_BYTES = 64 * 1024
private const val CONNECT_TIMEOUT_MS = 20_000
private const val READ_TIMEOUT_MS = 30_000
private const val PROGRESS_INTERVAL_MS = 250L
private const val BYTES_PER_KIB = 1024L
private val DOCUMENT_COLUMNS = arrayOf(
    DocumentsContract.Document.COLUMN_DOCUMENT_ID,
    DocumentsContract.Document.COLUMN_DISPLAY_NAME,
    DocumentsContract.Document.COLUMN_MIME_TYPE
)

/** Where imports put the game folder: the first place [findGameDataDir] looks. */
internal fun importDirIn(context: Context) = File(context.getExternalFilesDir(null), GAME_DIR_NAME)

/** The game folder holding GTA2's data, if a previous import or copy already put it in place. */
fun findGameDataDir(context: Context): File? =
    firstGameDataDir(listOf(importDirIn(context), File(context.filesDir, GAME_DIR_NAME)), File::canRead)

/** What the import screen needs from the app around it. */
internal interface ImportHost {
    val cacheDir: File
    val importDir: File
    val contentResolver: ContentResolver
    fun findGameData(): File?
    fun runOnUiThread(action: Runnable)
    fun pickFolder()
    fun onGameDataReady(gameDir: File)
}

internal fun activityImportHost(activity: Activity, onPickFolder: () -> Unit, onReady: (File) -> Unit): ImportHost =
    object : ImportHost {
        override val cacheDir: File get() = activity.cacheDir
        override val importDir: File get() = importDirIn(activity)
        override val contentResolver: ContentResolver get() = activity.contentResolver
        override fun findGameData() = findGameDataDir(activity)
        override fun runOnUiThread(action: Runnable) = activity.runOnUiThread(action)
        override fun pickFolder() = onPickFolder()
        override fun onGameDataReady(gameDir: File) = onReady(gameDir)
    }

private sealed interface DownloadAttempt {
    data object Complete : DownloadAttempt

    data class Dropped(val total: Long?, val cause: Exception) : DownloadAttempt
}

/** Passes writes through, reporting the bytes written after [bytes] at most every [PROGRESS_INTERVAL_MS]. */
private class ProgressOutputStream(out: OutputStream, private var bytes: Long, private val report: (Long) -> Unit) :
    FilterOutputStream(out) {
    private var reportedAt = 0L

    override fun write(b: Int) {
        out.write(b)
        advance(1)
    }

    override fun write(b: ByteArray, off: Int, len: Int) {
        out.write(b, off, len)
        advance(len)
    }

    private fun advance(n: Int) {
        bytes += n
        val now = SystemClock.elapsedRealtime()
        if (now - reportedAt >= PROGRESS_INTERVAL_MS) {
            reportedAt = now
            report(bytes)
        }
    }
}

internal fun kib(bytes: Long) = (bytes / BYTES_PER_KIB).toInt()

/**
 * First-run screen: download and unpack the installer, or copy a data folder the user picks. Hands the game folder
 * to [ImportHost.onGameDataReady] once it finds the game data.
 */
internal class GameDataImportScreen(private val root: FrameLayout, private val host: ImportHost) {
    private val context = root.context
    private val info = TextView(context).apply {
        textSize = 15f
        setTextColor(Color.LTGRAY)
        gravity = Gravity.CENTER
        setPadding(0, 24, 0, 32)
    }
    private val urlInput = EditText(context).apply {
        setText(DEFAULT_INSTALLER_URL)
        hint = context.getString(R.string.setup_url_hint)
        setTextColor(Color.WHITE)
        setHintTextColor(Color.GRAY)
        isSingleLine = true
        inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
        importantForAutofill = View.IMPORTANT_FOR_AUTOFILL_NO
    }
    private val downloadButton = Button(context).apply {
        text = context.getString(R.string.setup_download_unpack)
        setOnClickListener {
            when (val url = installerUrl(urlInput.text?.toString().orEmpty())) {
                null -> render(ImportState.InvalidUrl)
                else -> downloadAndUnpack(url)
            }
        }
    }
    private val pickButton = Button(context).apply {
        text = context.getString(R.string.setup_select_folder)
        setOnClickListener { host.pickFolder() }
    }
    private val screen = LinearLayout(context).apply {
        orientation = LinearLayout.VERTICAL
        gravity = Gravity.CENTER
        setPadding(64, 48, 64, 48)
        addView(
            TextView(context).apply {
                text = context.getString(R.string.setup_title)
                textSize = 26f
                setTextColor(Color.rgb(255, 196, 40))
                gravity = Gravity.CENTER
            }
        )
        addView(info)
        addView(
            LinearLayout(context).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                setPadding(0, 16, 0, 0)
                addView(urlInput, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
                addView(downloadButton)
            }
        )
        addView(pickButton)
        addView(
            Button(context).apply {
                text = context.getString(R.string.setup_retry)
                setOnClickListener { host.findGameData()?.let(host::onGameDataReady) }
            }
        )
    }

    fun show() {
        root.removeAllViews()
        root.addView(screen)
        render(ImportState.Welcome)
    }

    private fun text(state: ImportState): String = when (state) {
        is ImportState.Downloading -> state.total?.let {
            context.getString(R.string.setup_downloading, kib(state.bytes), kib(it))
        } ?: context.getString(R.string.setup_downloading_unknown, kib(state.bytes))
        ImportState.ExtractingZip -> context.getString(R.string.setup_extracting_zip)
        ImportState.UnpackingInstaller -> context.getString(R.string.setup_unpacking_installer)
        ImportState.Scanning -> context.getString(R.string.setup_scanning)
        is ImportState.Importing -> plural(R.plurals.setup_importing, state.files)
        ImportState.Welcome -> context.getString(R.string.setup_info)
        ImportState.InvalidUrl -> context.getString(R.string.setup_invalid_url)
        ImportState.NoData -> context.getString(R.string.setup_no_data)
        is ImportState.Incomplete -> plural(R.plurals.setup_import_incomplete, state.files)
        is ImportState.DownloadFailed -> context.getString(R.string.setup_download_failed, state.reason)
        is ImportState.ImportFailed -> context.getString(R.string.setup_import_failed, state.reason)
    }

    private fun plural(id: Int, count: Int) = context.resources.getQuantityString(id, count, count)

    private fun render(state: ImportState) {
        info.text = text(state)
        val idle = when (state) {
            is ImportState.Busy -> false
            is ImportState.Settled -> true
        }
        urlInput.isEnabled = idle
        downloadButton.isEnabled = idle
        pickButton.isEnabled = idle
    }

    private fun post(state: ImportState) = host.runOnUiThread { render(state) }

    /** Hands over the game data if it is in place now, else shows [missing]. */
    private fun settle(missing: ImportState.Settled) =
        host.runOnUiThread { host.findGameData()?.let(host::onGameDataReady) ?: render(missing) }

    private fun downloadAndUnpack(url: URL) {
        render(ImportState.Downloading(0L, null))
        Thread {
            val download = File(host.cacheDir, DOWNLOAD_FILE_NAME)
            val installer = File(host.cacheDir, INSTALLER_FILE_NAME)
            try {
                download.delete()
                download(url, download)
                unpackDownload(download, installer)
                settle(ImportState.NoData)
            } catch (e: Exception) {
                download.delete()
                installer.delete()
                post(ImportState.DownloadFailed(e.message.orEmpty()))
            }
        }.start()
    }

    private fun download(url: URL, file: File) {
        val end = RETRY_ATTEMPTS.fold(attempt(url, file, null)) { last, _ ->
            when (last) {
                DownloadAttempt.Complete -> last
                is DownloadAttempt.Dropped -> attempt(url, file, last.total)
            }
        }
        when (end) {
            DownloadAttempt.Complete -> Unit
            is DownloadAttempt.Dropped -> throw end.cause
        }
    }

    /** One connection, resuming after the bytes already in [file]. */
    private fun attempt(url: URL, file: File, knownTotal: Long?): DownloadAttempt = try {
        val connection = url.openConnection() as HttpURLConnection
        try {
            exchange(connection, file, knownTotal)
        } finally {
            connection.disconnect()
        }
    } catch (e: IOException) {
        DownloadAttempt.Dropped(knownTotal, e)
    }

    private fun exchange(connection: HttpURLConnection, file: File, knownTotal: Long?): DownloadAttempt {
        val onDisk = file.length()
        connection.instanceFollowRedirects = true
        connection.connectTimeout = CONNECT_TIMEOUT_MS
        connection.readTimeout = READ_TIMEOUT_MS
        if (onDisk > 0L) connection.setRequestProperty("Range", "bytes=$onDisk-")
        val length = connection.contentLengthLong.takeIf { it > 0L }
        return when (val response = classifyResponse(connection.responseCode, length, onDisk, knownTotal)) {
            is DownloadResponse.Fresh -> receive(connection, file, 0L, response.total)
            is DownloadResponse.Resume -> receive(connection, file, onDisk, response.total)
            is DownloadResponse.Failed ->
                DownloadAttempt.Dropped(knownTotal, IllegalStateException("HTTP ${response.code}"))
        }
    }

    private fun receive(connection: HttpURLConnection, file: File, from: Long, total: Long?): DownloadAttempt = try {
        connection.inputStream.use { input ->
            ProgressOutputStream(FileOutputStream(file, from > 0L), from) { post(ImportState.Downloading(it, total)) }
                .use { input.copyTo(it, COPY_BUFFER_BYTES) }
        }
        DownloadAttempt.Complete
    } catch (e: IOException) {
        DownloadAttempt.Dropped(total, e)
    }

    private fun unpackDownload(download: File, installer: File) {
        host.importDir.mkdirs()
        val head = ByteArray(DOWNLOAD_MAGIC_BYTES).also { head -> download.inputStream().use { it.read(head) } }
        val toUnpack = when (downloadKind(head)) {
            DownloadKind.ZIP -> {
                post(ImportState.ExtractingZip)
                unzip(download, installer).also { download.delete() }
            }
            DownloadKind.INSTALLER -> download
        }
        toUnpack?.let(::unpackInstaller)
    }

    /** Saves the archive's game data below the game folder; the installer's file if the archive holds one. */
    private fun unzip(zip: File, installer: File): File? =
        ZipInputStream(BufferedInputStream(zip.inputStream(), COPY_BUFFER_BYTES)).use { entries ->
            generateSequence { entries.nextEntry }.firstNotNullOfOrNull { entry ->
                when (val kind = zipEntryKind(entry.name, entry.isDirectory)) {
                    ZipEntryKind.Installer -> installer.also { save(entries, it) }
                    is ZipEntryKind.Data -> {
                        save(entries, File(host.importDir, kind.path))
                        null
                    }
                    ZipEntryKind.Skip -> null
                }
            }
        }

    private fun save(entries: ZipInputStream, file: File) {
        file.parentFile?.mkdirs()
        file.outputStream().use { entries.copyTo(it, COPY_BUFFER_BYTES) }
    }

    private fun unpackInstaller(installer: File) {
        post(ImportState.UnpackingInstaller)
        val unpacked = if (NsisUnpacker.isNsisInstaller(installer)) {
            NsisUnpacker.unpack(installer, host.importDir) { post(ImportState.Importing(it)) }
        } else {
            GameDataImportNative.unpackInstaller(installer, host.importDir)
        }
        installer.delete()
        check(unpacked.getOrThrow() > 0) { "the installer held no game data" }
    }

    fun importFromTreeUri(treeUri: Uri) {
        render(ImportState.Scanning)
        Thread {
            try {
                val rootId = DocumentsContract.getTreeDocumentId(treeUri)
                when (val source = sourceDocument(rootId, children(treeUri, rootId))) {
                    null -> post(ImportState.NoData)
                    else -> {
                        val copied = copyTree(treeUri, source, File(host.importDir, DATA_DIR_NAME), 0, 0)
                        settle(ImportState.Incomplete(copied))
                    }
                }
            } catch (e: Exception) {
                post(ImportState.ImportFailed(e.message.orEmpty()))
            }
        }.start()
    }

    private fun children(tree: Uri, docId: String): List<DocumentRow> =
        host.contentResolver
            .query(DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId), DOCUMENT_COLUMNS, null, null, null)
            ?.use { cursor ->
                generateSequence { cursor.takeIf(Cursor::moveToNext) }.mapNotNull(::documentRow).toList()
            }
            .orEmpty()

    private fun documentRow(cursor: Cursor): DocumentRow? {
        val id = cursor.getString(0)
        val name = cursor.getString(1)
        return if (id == null || name == null) {
            null
        } else {
            DocumentRow(id, name, cursor.getString(2) == DocumentsContract.Document.MIME_TYPE_DIR)
        }
    }

    /** Copies [docId]'s tree into [dest]; the files copied so far, counting on from [copiedBefore]. */
    private fun copyTree(tree: Uri, docId: String, dest: File, depth: Int, copiedBefore: Int): Int {
        check(depth <= MAX_COPY_DEPTH) { "folders nested deeper than $MAX_COPY_DEPTH levels" }
        dest.mkdirs()
        return children(tree, docId).fold(copiedBefore) { copied, row ->
            if (row.isDirectory) {
                copyTree(tree, row.id, File(dest, row.name), depth + 1, copied)
            } else {
                val document = DocumentsContract.buildDocumentUriUsingTree(tree, row.id)
                host.contentResolver.openInputStream(document)?.use { input ->
                    File(dest, row.name).outputStream().use { input.copyTo(it, COPY_BUFFER_BYTES) }
                }
                (copied + 1).also { if (it % PROGRESS_EVERY_FILES == 0) post(ImportState.Importing(it)) }
            }
        }
    }
}
