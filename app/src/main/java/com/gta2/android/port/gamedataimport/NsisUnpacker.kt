package com.gta2.android.port.gamedataimport

import java.io.BufferedInputStream
import java.io.DataInputStream
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder
import org.tukaani.xz.LZMAInputStream

/** Why the installer could not be unpacked. */
enum class UnpackError {
    HEADER_NOT_FOUND,
    STREAM_TRUNCATED,
    UNSUPPORTED_COMPRESSION,
    INVALID_HEADER_SIZE,
    INVALID_ENTRY_TABLE,
    FILE_TOO_LARGE,
}

/** One file to extract: where its data starts in the solid stream and its path below the game folder. */
private class NsisItem(val dataOffset: Long, val path: String)

private class EntryTable(val offset: Int, val count: Int, val strings: ByteArray)

private class Entry(val which: Int, val p0: Int, val p1: Int, val p2: Int)

/** Lightweight NSIS-3 Solid LZMA unpacker for gtamp.com's gta2-installer.exe. */
object NsisUnpacker {

    private val NSIS_SIG =
        byteArrayOf(
            0xEF.toByte(),
            0xBE.toByte(),
            0xAD.toByte(),
            0xDE.toByte(),
            'N'.code.toByte(),
            'u'.code.toByte(),
            'l'.code.toByte(),
            'l'.code.toByte(),
            's'.code.toByte(),
            'o'.code.toByte(),
            'f'.code.toByte(),
            't'.code.toByte(),
            'I'.code.toByte(),
            'n'.code.toByte(),
            's'.code.toByte(),
            't'.code.toByte(),
        )

    private const val EW_CREATEDIR = 11
    private const val EW_EXTRACTFILE = 20

    // flags, then the signature, then the header and data lengths; the compressed stream follows
    private const val FIRST_HEADER_BYTES = 28
    private const val FLAGS_BYTES = 4
    private const val SCAN_BYTES = 512L * 1024L
    private const val LZMA_PROPS = 0x5D.toByte()
    private const val LZMA_PROBE_BYTES = 6
    private const val DICT_SIZE_BYTES = 4
    // flags, then eight blocks of (offset, count)
    private const val COMMON_HEADER_BYTES = 4 + 8 * 8
    private const val BLOCK_BYTES = 8
    private const val ENTRIES_BLOCK = 2
    private const val STRINGS_BLOCK = 3
    private const val LANG_TABLES_BLOCK = 4
    private const val ENTRY_BYTES = 28
    private const val MAX_HEADER_BYTES = 16 * 1024 * 1024
    private const val MAX_ENTRIES = 65_536
    // GTA2's largest data files (the audio banks and movies) are tens of megabytes.
    private const val MAX_FILE_BYTES = 512L * 1024 * 1024
    private const val COPY_BUFFER_BYTES = 64 * 1024
    private const val U32_MASK = 0xFFFFFFFFL
    private const val BYTE_MASK = 0xFF
    private val NSIS_CODES = 1..4
    private const val NSIS_CODE_ARG_BYTES = 2

    fun isNsisInstaller(file: File): Boolean = findHeaderOffset(file) != null

    private fun findHeaderOffset(file: File): Long? {
        val head = ByteArray(file.length().coerceAtMost(SCAN_BYTES).toInt())
        FileInputStream(file).use { it.read(head) }
        return headerOffset(head)
    }

    /** Where the first header starts in [head]: the first place one fits whole with the signature after its flags. */
    private fun headerOffset(head: ByteArray): Long? =
        (0..head.size - FIRST_HEADER_BYTES)
            .firstOrNull { at ->
                NSIS_SIG.indices.all { head[at + FLAGS_BYTES + it] == NSIS_SIG[it] }
            }
            ?.toLong()

    private fun readNsisString(strings: ByteArray, offset: Int): String {
        if (offset < 0 || offset >= strings.size) return ""
        val sb = StringBuilder()
        var i = offset
        while (i < strings.size && strings[i].toInt() != 0) {
            val b = strings[i].toInt() and BYTE_MASK
            if (b in NSIS_CODES) {
                // NSIS special code (var / shell / lang): skip its 2-byte argument
                i += 1 + NSIS_CODE_ARG_BYTES
            } else {
                sb.append(b.toChar())
                i++
            }
        }
        return sb.toString()
    }

    private fun blockAt(block: Int) = FLAGS_BYTES + block * BLOCK_BYTES

    /** The entry table and strings the header points at, or null when they do not fit inside it. */
    private fun entryTable(header: ByteArray): EntryTable? {
        val bb = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
        val entriesOff = bb.getInt(blockAt(ENTRIES_BLOCK))
        val entriesNum = bb.getInt(blockAt(ENTRIES_BLOCK) + Int.SIZE_BYTES)
        val stringsOff = bb.getInt(blockAt(STRINGS_BLOCK))
        val fits =
            entriesNum in 0..MAX_ENTRIES &&
                entriesOff >= 0 &&
                entriesOff.toLong() + entriesNum.toLong() * ENTRY_BYTES <= header.size &&
                stringsOff in header.indices
        if (!fits) return null
        val stringsEnd =
            bb.getInt(blockAt(LANG_TABLES_BLOCK)).takeIf { it in (stringsOff + 1)..header.size } ?: header.size
        return EntryTable(entriesOff, entriesNum, header.copyOfRange(stringsOff, stringsEnd))
    }

    private fun path(strings: ByteArray, offset: Int) = readNsisString(strings, offset).replace('\\', '/').trim('/')

    private fun extractItem(entry: Entry, dir: String, strings: ByteArray): NsisItem? {
        if (entry.which != EW_EXTRACTFILE) return null
        val name = path(strings, entry.p1)
        val rel = if (dir.isEmpty()) name else "$dir/$name"
        val wanted = name.isNotEmpty() && ".." !in name && rel.startsWith("data/", ignoreCase = true)
        return if (wanted) NsisItem(entry.p2.toLong() and U32_MASK, rel) else null
    }

    /** The game data files the script extracts, in stream order; each takes the folder the last CreateDir set. */
    private fun parseItems(header: ByteArray, table: EntryTable): List<NsisItem> {
        val bb = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
        val entries =
            (0 until table.count).map { idx ->
                val at = table.offset + idx * ENTRY_BYTES
                Entry(bb.getInt(at), bb.getInt(at + 4), bb.getInt(at + 8), bb.getInt(at + 12))
            }
        val dirs =
            entries.runningFold("") { dir, entry ->
                if (entry.which == EW_CREATEDIR && entry.p1 != 0) path(table.strings, entry.p0) else dir
            }
        return entries
            .zip(dirs)
            .mapNotNull { (entry, dir) -> extractItem(entry, dir, table.strings) }
            .sortedBy { it.dataOffset }
    }

    // A failure is an IllegalStateException named after its UnpackError.
    fun unpack(exeFile: File, outDir: File, onProgress: ((Int) -> Unit)? = null): Result<Int> = runCatching {
        val firstHdrOff = checkNotNull(findHeaderOffset(exeFile)) { UnpackError.HEADER_NOT_FOUND.name }
        FileInputStream(exeFile).use { fis ->
            fis.channel.position(firstHdrOff + FIRST_HEADER_BYTES)
            val dis = solidStream(BufferedInputStream(fis, COPY_BUFFER_BYTES))
            val hdrLen = Integer.reverseBytes(dis.readInt())
            check(hdrLen in COMMON_HEADER_BYTES..MAX_HEADER_BYTES) { UnpackError.INVALID_HEADER_SIZE.name }
            val hdr = ByteArray(hdrLen)
            dis.readFully(hdr)
            val table = checkNotNull(entryTable(hdr)) { UnpackError.INVALID_ENTRY_TABLE.name }
            val items = parseItems(hdr, table)
            check(items.isNotEmpty()) { UnpackError.INVALID_HEADER_SIZE.name }
            extractAll(dis, items, outDir, onProgress)
        }
    }

    /** The decompressed solid stream that follows the first header. */
    private fun solidStream(bis: BufferedInputStream): DataInputStream {
        bis.mark(LZMA_PROBE_BYTES)
        val props = ByteArray(LZMA_PROBE_BYTES)
        check(bis.read(props) >= LZMA_PROBE_BYTES) { UnpackError.STREAM_TRUNCATED.name }
        bis.reset()
        val lzmaSkip =
            when (LZMA_PROPS) {
                props[0] -> 0
                props[1] -> 1
                else -> error(UnpackError.UNSUPPORTED_COMPRESSION.name)
            }
        repeat(lzmaSkip) { bis.read() }
        val propByte = bis.read()
        val dictBytes = ByteArray(DICT_SIZE_BYTES)
        check(bis.read(dictBytes) == DICT_SIZE_BYTES) { UnpackError.STREAM_TRUNCATED.name }
        val dictSize = ByteBuffer.wrap(dictBytes).order(ByteOrder.LITTLE_ENDIAN).int
        val lzma = LZMAInputStream(bis, -1L, propByte.toByte(), dictSize)
        return DataInputStream(BufferedInputStream(lzma, COPY_BUFFER_BYTES))
    }

    // The solid stream's cursor starts at 0 right after the NSIS header; items are sorted by where their data starts.
    // The files extracted, up to where the stream ends.
    private fun extractAll(
        dis: DataInputStream,
        items: List<NsisItem>,
        outDir: File,
        onProgress: ((Int) -> Unit)?,
    ): Int {
        var cursor = 0L
        var extracted = 0
        val copyBuf = ByteArray(COPY_BUFFER_BYTES)
        for (item in items) {
            if (item.dataOffset < cursor) continue
            cursor = skipTo(dis, copyBuf, cursor, item.dataOffset) ?: return extracted
            val fileSize = Integer.reverseBytes(dis.readInt()).toLong() and U32_MASK
            check(fileSize <= MAX_FILE_BYTES) { UnpackError.FILE_TOO_LARGE.name }
            cursor += Int.SIZE_BYTES + copyOut(dis, copyBuf, fileSize, File(outDir, item.path))
            extracted++
            if (extracted % PROGRESS_EVERY_FILES == 0) {
                onProgress?.invoke(extracted)
            }
        }
        return extracted
    }

    /** Reads forward from [cursor] to [target]; the new cursor, or null at the end of the stream. */
    private fun skipTo(dis: DataInputStream, buf: ByteArray, cursor: Long, target: Long): Long? {
        var at = cursor
        while (at < target) {
            val r = dis.read(buf, 0, (target - at).coerceAtMost(buf.size.toLong()).toInt())
            if (r < 0) return null
            at += r
        }
        return at
    }

    /** Copies [size] bytes (fewer when the stream ends) into [file]; how many were copied. */
    private fun copyOut(dis: DataInputStream, buf: ByteArray, size: Long, file: File): Long {
        file.parentFile?.mkdirs()
        var copied = 0L
        FileOutputStream(file).use { fos ->
            var r = 0
            while (copied < size && r >= 0) {
                r = dis.read(buf, 0, (size - copied).coerceAtMost(buf.size.toLong()).toInt())
                if (r > 0) {
                    fos.write(buf, 0, r)
                    copied += r
                }
            }
        }
        return copied
    }
}
