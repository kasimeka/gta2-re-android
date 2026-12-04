package com.gta2.android.port.gamedataimport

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
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.TextView
import androidx.core.widget.doAfterTextChanged
import com.gta2.android.R
import java.io.BufferedInputStream
import java.io.File
import java.io.FileOutputStream
import java.io.FilterOutputStream
import java.io.IOException
import java.io.OutputStream
import java.net.HttpURLConnection
import java.net.URL
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.CancellationException
import java.util.concurrent.ExecutorService
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference
import java.util.zip.ZipInputStream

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
private val DEFAULT_SOURCE = InstallerSource.CURRENT
private val DOCUMENT_COLUMNS =
    arrayOf(
        DocumentsContract.Document.COLUMN_DOCUMENT_ID,
        DocumentsContract.Document.COLUMN_DISPLAY_NAME,
        DocumentsContract.Document.COLUMN_MIME_TYPE,
    )

// Imports waiting behind the running one: only a cancelled import that has not stopped yet holds the worker.
private const val MAX_QUEUED_IMPORTS = 2

// Every import's file work, one at a time, so a cancelled import has cleaned up before the next one starts.
private val importWorker: ExecutorService =
    ThreadPoolExecutor(1, 1, 0L, TimeUnit.MILLISECONDS, ArrayBlockingQueue(MAX_QUEUED_IMPORTS))

/** Where imports put the game folder: the first place [findGameDataDir] looks. */
internal fun importDirIn(context: Context) = File(context.getExternalFilesDir(null), GAME_DIR_NAME)

/** Where a game folder may be, in the order [findGameDataDir] looks. */
internal fun gameDirsIn(context: Context) = listOf(importDirIn(context), File(context.filesDir, GAME_DIR_NAME))

/** The game folder holding GTA2's data, if a previous import or copy already put it in place. */
fun findGameDataDir(context: Context): File? = firstGameDataDir(gameDirsIn(context), File::canRead)

/** The game folder an import replaces the data of: the one in use, else where imports go. */
internal fun importTargetIn(context: Context) = ImportDirs(findGameDataDir(context) ?: importDirIn(context))

/** What the import screen needs from the app around it. */
internal interface ImportHost {
    val cacheDir: File
    val contentResolver: ContentResolver

    fun runOnUiThread(action: Runnable)

    fun pickFolder(onPicked: (Uri) -> Unit)

    /** On the UI thread once an import completed, moved in or waiting as its [ImportMode] says. */
    fun onImportReady()
}

/** Fills [root] with the first-run import; [onReady] once the game data is in place (also the retry button). */
internal fun showFirstRunImport(activity: Activity, root: FrameLayout, picker: FolderPicker, onReady: () -> Unit) {
    val host = activityImportHost(activity, picker, onReady)
    GameDataImportScreen(activity, host, ImportMode.FIRST_RUN, importTargetIn(activity)).showFirstRun(root, onReady)
}

internal fun activityImportHost(activity: Activity, picker: FolderPicker, onReady: () -> Unit): ImportHost =
    object : ImportHost {
        override val cacheDir: File
            get() = activity.cacheDir

        override val contentResolver: ContentResolver
            get() = activity.contentResolver

        override fun runOnUiThread(action: Runnable) = activity.runOnUiThread(action)

        override fun pickFolder(onPicked: (Uri) -> Unit) = picker.pick(onPicked)

        override fun onImportReady() = onReady()
    }

private sealed interface DownloadAttempt {
    data object Complete : DownloadAttempt

    data class Dropped(val total: Long?, val cause: Exception) : DownloadAttempt
}

/** A download of [url] into [file] for [run]; [expected] is the offered source's measured size. */
private class Download(val url: URL, val file: File, val expected: Long?, val run: ImportRun)

/** One import; cancelling and finishing race for it and exactly one wins. */
private class ImportRun {
    private enum class Phase {
        RUNNING,
        CANCELLED,
        FINISHING,
    }

    private val phase = AtomicReference(Phase.RUNNING)

    /** Stops the import unless it already began moving its data into place. */
    fun cancel() {
        phase.compareAndSet(Phase.RUNNING, Phase.CANCELLED)
    }

    /** Throws [CancellationException] once the import was cancelled. */
    fun ensureRunning() {
        if (phase.get() == Phase.CANCELLED) throw CancellationException()
    }

    /** Claims the import for moving its data into place, so a later cancel no longer stops it. */
    fun beginFinishing() {
        if (!phase.compareAndSet(Phase.RUNNING, Phase.FINISHING)) throw CancellationException()
    }
}

/** Passes writes through, reporting the bytes written after [bytes] at most every [PROGRESS_INTERVAL_MS]. */
private class ProgressOutputStream(
    out: OutputStream,
    private var bytes: Long,
    private val run: ImportRun,
    private val report: (Long) -> Unit,
) : FilterOutputStream(out) {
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
        run.ensureRunning()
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
 * Downloads and unpacks an installer, or copies a data folder the player picks, into [ImportDirs.staging]; only a
 * complete import goes on to replace the data in [ImportDirs.target], as [mode] says. Shown on the first-run screen
 * ([showFirstRun]) or inside a dialog ([body]).
 */
internal class GameDataImportScreen(
    private val context: Context,
    private val host: ImportHost,
    private val mode: ImportMode,
    private val dirs: ImportDirs,
) {
    private var run: ImportRun? = null
    private val info =
        TextView(context).apply {
            textSize = 15f
            setTextColor(Color.LTGRAY)
            gravity = Gravity.CENTER
            setPadding(0, 24, 0, 32)
        }
    private val urlInput =
        EditText(context).apply {
            setText(DEFAULT_SOURCE.url)
            hint = context.getString(R.string.setup_url_hint)
            setTextColor(Color.WHITE)
            setHintTextColor(Color.GRAY)
            isSingleLine = true
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_URI
            importantForAutofill = View.IMPORTANT_FOR_AUTOFILL_NO
        }
    private val sourceButtons =
        InstallerSource.entries.associateWith { source ->
            RadioButton(context).apply {
                id = View.generateViewId()
                val label = context.getString(source.label)
                text = context.getString(R.string.setup_source, label, megabytes(source.bytes))
                setTextColor(Color.WHITE)
                setOnCheckedChangeListener { _, checked -> if (checked) urlInput.setText(source.url) }
            }
        }
    private val sources =
        RadioGroup(context).apply {
            sourceButtons.values.forEach(::addView)
            this.check(sourceButtons.getValue(DEFAULT_SOURCE).id)
            // A typed URL selects the source it names, or none.
            urlInput.doAfterTextChanged { text ->
                when (val named = InstallerSource.entries.firstOrNull { it.url == text?.toString()?.trim() }) {
                    null -> clearCheck()
                    else -> this.check(sourceButtons.getValue(named).id)
                }
            }
        }
    private val downloadButton =
        Button(context).apply {
            text = context.getString(R.string.setup_download_unpack)
            setOnClickListener {
                when (val url = installerUrl(urlInput.text?.toString().orEmpty())) {
                    null -> render(ImportState.InvalidUrl)
                    else -> downloadAndUnpack(url)
                }
            }
        }
    private val pickButton =
        Button(context).apply {
            text = context.getString(R.string.setup_select_folder)
            setOnClickListener { host.pickFolder(::importFromTreeUri) }
        }

    /** The info line, the download sources and the folder button. */
    val body: LinearLayout =
        LinearLayout(context).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            addView(info)
            addView(sources)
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
        }

    init {
        render(ImportState.Welcome)
    }

    /** Fills [root] with the title, [body] and a button that calls [onRetry]. */
    fun showFirstRun(root: FrameLayout, onRetry: () -> Unit) {
        root.removeAllViews()
        root.addView(
            LinearLayout(context).apply {
                orientation = LinearLayout.VERTICAL
                gravity = Gravity.CENTER
                setPadding(FIRST_RUN_PAD_X, FIRST_RUN_PAD_Y, FIRST_RUN_PAD_X, FIRST_RUN_PAD_Y)
                addView(
                    TextView(context).apply {
                        text = context.getString(R.string.setup_title)
                        textSize = TITLE_SP
                        setTextColor(TITLE_GOLD)
                        gravity = Gravity.CENTER
                    }
                )
                addView(body)
                addView(
                    Button(context).apply {
                        text = context.getString(R.string.setup_retry)
                        setOnClickListener { onRetry() }
                    }
                )
            }
        )
    }

    /** Stops the import running, if any, unless its data is already moving into place. */
    fun cancel() {
        run?.cancel()
    }

    private fun text(state: ImportState): String =
        when (state) {
            is ImportState.Downloading ->
                state.total?.let {
                    context.getString(R.string.setup_downloading, kib(state.bytes), kib(it))
                } ?: context.getString(R.string.setup_downloading_unknown, kib(state.bytes))
            ImportState.ExtractingZip -> context.getString(R.string.setup_extracting_zip)
            ImportState.UnpackingInstaller -> context.getString(R.string.setup_unpacking_installer)
            ImportState.Scanning -> context.getString(R.string.setup_scanning)
            is ImportState.Importing -> plural(R.plurals.setup_importing, state.files)
            ImportState.Welcome -> context.getString(mode.welcome)
            ImportState.Ready -> context.getString(R.string.setup_ready)
            ImportState.InvalidUrl -> context.getString(R.string.setup_invalid_url)
            ImportState.NoData -> context.getString(R.string.setup_no_data)
            is ImportState.Incomplete -> plural(R.plurals.setup_import_incomplete, state.files)
            is ImportState.DownloadFailed -> context.getString(R.string.setup_download_failed, state.reason)
            is ImportState.ImportFailed -> context.getString(R.string.setup_import_failed, state.reason)
        }

    private fun plural(id: Int, count: Int) = context.resources.getQuantityString(id, count, count)

    private fun render(state: ImportState) {
        info.text = text(state)
        val idle =
            when (state) {
                is ImportState.Busy -> false
                is ImportState.Settled -> true
            }
        sourceButtons.values.forEach { it.isEnabled = idle }
        urlInput.isEnabled = idle
        downloadButton.isEnabled = idle
        pickButton.isEnabled = idle
    }

    private fun post(state: ImportState) = host.runOnUiThread { render(state) }

    /**
     * Runs [stage] on the import worker to fill the empty staging folder; it returns what to show when the import ends.
     * A cancelled import shows nothing; a failure shows [failed] with the reason.
     */
    private fun importInBackground(
        first: ImportState.Busy,
        failed: (String) -> ImportState.Settled,
        stage: (ImportRun) -> ImportState.Settled,
    ) {
        val current = ImportRun().also { run = it }
        render(first)
        try {
            importWorker.execute { stageAndSettle(current, failed, stage) }
        } catch (e: RejectedExecutionException) {
            render(failed(e.message.orEmpty()))
        }
    }

    private fun stageAndSettle(
        current: ImportRun,
        failed: (String) -> ImportState.Settled,
        stage: (ImportRun) -> ImportState.Settled,
    ) {
        val end =
            try {
                dirs.staging.deleteRecursively()
                check(dirs.staging.mkdirs()) { "could not create ${dirs.staging}" }
                stage(current)
            } catch (_: CancellationException) {
                null
            } catch (
                // Any failure while staging is shown to the player; the import thread must not die of it.
                @Suppress("TooGenericExceptionCaught") e: Exception) {
                failed(e.message.orEmpty())
            } finally {
                dirs.staging.deleteRecursively()
            }
        end?.let { state -> host.runOnUiThread { settle(state) } }
    }

    private fun settle(state: ImportState.Settled) {
        render(state)
        when (state) {
            ImportState.Ready -> host.onImportReady()
            ImportState.Welcome,
            ImportState.InvalidUrl,
            ImportState.NoData,
            is ImportState.Incomplete,
            is ImportState.DownloadFailed,
            is ImportState.ImportFailed -> Unit
        }
    }

    /** [missing] unless the staging folder holds the game data, which then moves on as [mode] says. */
    private fun finishStaged(current: ImportRun, missing: ImportState.Settled): ImportState.Settled {
        if (firstGameDataDir(listOf(dirs.staging), File::canRead) == null) return missing
        current.beginFinishing()
        dirs.ready.deleteRecursively()
        check(dirs.staging.renameTo(dirs.ready)) { "could not move ${dirs.staging} to ${dirs.ready}" }
        when (mode) {
            ImportMode.FIRST_RUN -> commitReadyImport(dirs).getOrThrow()
            ImportMode.SWAP -> Unit
        }
        return ImportState.Ready
    }

    private fun downloadAndUnpack(url: URL) {
        val expected = expectedBytes(url)
        importInBackground(ImportState.Downloading(0L, expected), ImportState::DownloadFailed) { current ->
            val download = File(host.cacheDir, DOWNLOAD_FILE_NAME)
            val installer = File(host.cacheDir, INSTALLER_FILE_NAME)
            try {
                download.delete()
                download(Download(url, download, expected, current))
                unpackDownload(download, installer, current)
                finishStaged(current, ImportState.NoData)
            } finally {
                download.delete()
                installer.delete()
            }
        }
    }

    private fun download(job: Download) {
        val end =
            RETRY_ATTEMPTS.fold(attempt(job, null)) { last, _ ->
                when (last) {
                    DownloadAttempt.Complete -> last
                    is DownloadAttempt.Dropped -> attempt(job, last.total)
                }
            }
        when (end) {
            DownloadAttempt.Complete -> Unit
            is DownloadAttempt.Dropped -> throw end.cause
        }
    }

    /** One connection, resuming after the bytes already in the download's file. */
    private fun attempt(job: Download, knownTotal: Long?): DownloadAttempt =
        try {
            val connection = job.url.openConnection() as HttpURLConnection
            try {
                exchange(connection, job, knownTotal)
            } finally {
                connection.disconnect()
            }
        } catch (e: IOException) {
            DownloadAttempt.Dropped(knownTotal, e)
        }

    private fun exchange(connection: HttpURLConnection, job: Download, knownTotal: Long?): DownloadAttempt {
        val onDisk = job.file.length()
        connection.instanceFollowRedirects = true
        connection.connectTimeout = CONNECT_TIMEOUT_MS
        connection.readTimeout = READ_TIMEOUT_MS
        if (onDisk > 0L) connection.setRequestProperty("Range", "bytes=$onDisk-")
        val length = connection.contentLengthLong.takeIf { it > 0L }
        return when (val response = classifyResponse(connection.responseCode, length, onDisk, knownTotal)) {
            is DownloadResponse.Fresh -> receive(connection, job, 0L, response.total)
            is DownloadResponse.Resume -> receive(connection, job, onDisk, response.total)
            is DownloadResponse.Failed ->
                DownloadAttempt.Dropped(knownTotal, IllegalStateException("HTTP ${response.code}"))
        }
    }

    /** Saves the response after [from] bytes; progress shows the server's [total], else the source's measured size. */
    private fun receive(connection: HttpURLConnection, job: Download, from: Long, total: Long?): DownloadAttempt =
        try {
            val shownTotal = total ?: job.expected
            connection.inputStream.use { input ->
                ProgressOutputStream(FileOutputStream(job.file, from > 0L), from, job.run) {
                        post(ImportState.Downloading(it, shownTotal))
                    }
                    .use { input.copyTo(it, COPY_BUFFER_BYTES) }
            }
            DownloadAttempt.Complete
        } catch (e: IOException) {
            DownloadAttempt.Dropped(total, e)
        }

    private fun unpackDownload(download: File, installer: File, current: ImportRun) {
        val head = ByteArray(DOWNLOAD_MAGIC_BYTES).also { head -> download.inputStream().use { it.read(head) } }
        val toUnpack =
            when (downloadKind(head)) {
                DownloadKind.ZIP -> {
                    post(ImportState.ExtractingZip)
                    unzip(download, installer, current).also { download.delete() }
                }
                DownloadKind.INSTALLER -> download
            }
        toUnpack?.let { unpackInstaller(it, current) }
    }

    /** Saves the archive's game data below the staging folder; the installer's file if the archive holds one. */
    private fun unzip(zip: File, installer: File, current: ImportRun): File? =
        ZipInputStream(BufferedInputStream(zip.inputStream(), COPY_BUFFER_BYTES)).use { entries ->
            generateSequence { entries.nextEntry }
                .firstNotNullOfOrNull { entry ->
                    current.ensureRunning()
                    when (val kind = zipEntryKind(entry.name, entry.isDirectory)) {
                        ZipEntryKind.Installer -> installer.also { save(entries, it) }
                        is ZipEntryKind.Data -> {
                            save(entries, File(dirs.staging, kind.path))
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

    private fun unpackInstaller(installer: File, current: ImportRun) {
        post(ImportState.UnpackingInstaller)
        val unpacked =
            if (NsisUnpacker.isNsisInstaller(installer)) {
                NsisUnpacker.unpack(installer, dirs.staging) {
                    current.ensureRunning()
                    post(ImportState.Importing(it))
                }
            } else {
                GameDataImportNative.unpackInstaller(installer, dirs.staging)
            }
        installer.delete()
        current.ensureRunning()
        check(unpacked.getOrThrow() > 0) { "the installer held no game data" }
    }

    private fun importFromTreeUri(treeUri: Uri) =
        importInBackground(ImportState.Scanning, ImportState::ImportFailed) { current ->
            val rootId = DocumentsContract.getTreeDocumentId(treeUri)
            when (val source = sourceDocument(rootId, children(treeUri, rootId))) {
                null -> ImportState.NoData
                else -> {
                    val copied = copyTree(TreeCopy(treeUri, current), source, File(dirs.staging, DATA_DIR_NAME), 0, 0)
                    finishStaged(current, ImportState.Incomplete(copied))
                }
            }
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
    private fun copyTree(copy: TreeCopy, docId: String, dest: File, depth: Int, copiedBefore: Int): Int {
        check(depth <= MAX_COPY_DEPTH) { "folders nested deeper than $MAX_COPY_DEPTH levels" }
        dest.mkdirs()
        return children(copy.tree, docId).fold(copiedBefore) { copied, row ->
            copy.run.ensureRunning()
            if (row.isDirectory) {
                copyTree(copy, row.id, File(dest, row.name), depth + 1, copied)
            } else {
                val document = DocumentsContract.buildDocumentUriUsingTree(copy.tree, row.id)
                host.contentResolver.openInputStream(document)?.use { input ->
                    File(dest, row.name).outputStream().use { input.copyTo(it, COPY_BUFFER_BYTES) }
                }
                (copied + 1).also { if (it % PROGRESS_EVERY_FILES == 0) post(ImportState.Importing(it)) }
            }
        }
    }
}

/** A folder tree being copied in: the picked tree and the import run it belongs to. */
private class TreeCopy(val tree: Uri, val run: ImportRun)

private const val FIRST_RUN_PAD_X = 64
private const val FIRST_RUN_PAD_Y = 48
private const val TITLE_SP = 26f
private val TITLE_GOLD = Color.rgb(255, 196, 40)
