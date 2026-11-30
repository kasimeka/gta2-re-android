package com.gta2.android.gamedataimport

import java.io.File
import java.net.HttpURLConnection
import java.net.MalformedURLException
import java.net.URL

/** Files imported between two progress reports. */
internal const val PROGRESS_EVERY_FILES = 10

private val DATA_DIR_NAMES = listOf("data", "DATA")
private val TEXT_FILE_NAMES = listOf("e.gxt", "E.GXT")
private val URL_SCHEMES = listOf("http://", "https://")
private val ZIP_MAGIC = byteArrayOf(0x50, 0x4B)
private const val INSTALLER_NAME = "GTA2.exe"
private const val DATA_PREFIX = "data/"
private const val DATA_FOLDER_NAME = "data"
private val MAP_EXTENSIONS = listOf(".gmp", ".sty")

/** The first of [candidates] whose data folder holds the game's English text, as far as [readable] can tell. */
internal fun firstGameDataDir(candidates: List<File>, readable: (File) -> Boolean): File? =
    candidates.firstOrNull { dir ->
        DATA_DIR_NAMES.map { File(dir, it) }.any { data ->
            readable(data) && TEXT_FILE_NAMES.any { readable(File(data, it)) }
        }
    }

/** The installer URL typed in [text], or null unless it is a well-formed http(s) URL. */
internal fun installerUrl(text: String): URL? {
    val trimmed = text.trim()
    return if (URL_SCHEMES.none { trimmed.startsWith(it) }) {
        null
    } else {
        try {
            URL(trimmed)
        } catch (_: MalformedURLException) {
            null
        }
    }
}

/** What a server's answer to one download request means for the file on disk. */
internal sealed interface DownloadResponse {
    /** The whole file from its first byte; [total] when the server said. */
    data class Fresh(val total: Long?) : DownloadResponse

    /** The rest of the file after the bytes already on disk. */
    data class Resume(val total: Long?) : DownloadResponse

    data class Failed(val code: Int) : DownloadResponse
}

/** Classifies a response with [contentLength] bytes, [onDisk] bytes already saved and the size learnt so far. */
internal fun classifyResponse(code: Int, contentLength: Long?, onDisk: Long, knownTotal: Long?): DownloadResponse =
    when (code) {
        HttpURLConnection.HTTP_OK -> DownloadResponse.Fresh(contentLength)
        HttpURLConnection.HTTP_PARTIAL -> DownloadResponse.Resume(knownTotal ?: contentLength?.let { onDisk + it })
        else -> DownloadResponse.Failed(code)
    }

internal enum class DownloadKind {
    ZIP,
    INSTALLER
}

/** Bytes [downloadKind] reads from the start of a download. */
internal val DOWNLOAD_MAGIC_BYTES = ZIP_MAGIC.size

/** A download is a zip archive or else the installer itself, told apart by its first bytes. */
internal fun downloadKind(head: ByteArray): DownloadKind =
    if (head.copyOf(ZIP_MAGIC.size).contentEquals(ZIP_MAGIC)) DownloadKind.ZIP else DownloadKind.INSTALLER

/** What one entry of a downloaded zip archive is to the import. */
internal sealed interface ZipEntryKind {
    /** The installer at the archive's top level; the import unpacks it and reads no further. */
    data object Installer : ZipEntryKind

    /** A game data file, saved at [path] below the game folder. */
    data class Data(val path: String) : ZipEntryKind

    data object Skip : ZipEntryKind
}

internal fun zipEntryKind(name: String, isDirectory: Boolean): ZipEntryKind {
    val path = name.replace('\\', '/')
    return when {
        isDirectory || ".." in path -> ZipEntryKind.Skip
        '/' !in path && path.endsWith(INSTALLER_NAME, ignoreCase = true) -> ZipEntryKind.Installer
        else -> path.indexOf(DATA_PREFIX, ignoreCase = true).takeIf { it >= 0 }
            ?.let { ZipEntryKind.Data(path.substring(it)) }
            ?: ZipEntryKind.Skip
    }
}

/** One child of a picked folder, as the document provider lists it. */
internal class DocumentRow(val id: String, val name: String, val isDirectory: Boolean)

/**
 * The document to copy into the game's data folder: the picked folder's `data` folder, else the picked folder itself
 * when it holds maps or styles, else nothing.
 */
internal fun sourceDocument(rootId: String, children: List<DocumentRow>): String? =
    children.firstOrNull { it.isDirectory && it.name.equals(DATA_FOLDER_NAME, ignoreCase = true) }?.id
        ?: rootId.takeIf { children.any { row -> MAP_EXTENSIONS.any { row.name.endsWith(it, ignoreCase = true) } } }

/** What the import screen shows; [Busy] states turn its controls off until the work settles. */
internal sealed interface ImportState {
    sealed interface Busy : ImportState

    sealed interface Settled : ImportState

    data class Downloading(val bytes: Long, val total: Long?) : Busy

    data object ExtractingZip : Busy

    data object UnpackingInstaller : Busy

    data object Scanning : Busy

    data class Importing(val files: Int) : Busy

    data object Welcome : Settled

    data object InvalidUrl : Settled

    data object NoData : Settled

    data class Incomplete(val files: Int) : Settled

    data class DownloadFailed(val reason: String) : Settled

    data class ImportFailed(val reason: String) : Settled
}
