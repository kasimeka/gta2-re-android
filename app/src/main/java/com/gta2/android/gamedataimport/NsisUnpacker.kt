package com.gta2.android.gamedataimport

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
        while (i < strings.size) {
            val b = strings[i].toInt() and 0xFF
            if (b == 0) break
            if (b in 1..4) {
                // NSIS special code (var / shell / lang): skip 2-byte arg
                i += 3
                continue
            }
            sb.append(b.toChar())
            i++
        }
        return sb.toString()
    }

    private fun failure(error: UnpackError): Result<Int> = Result.failure(IllegalStateException(error.name))

    private fun blockAt(block: Int) = 4 + block * BLOCK_BYTES

    /** The entry table and strings the header points at, or null when they do not fit inside it. */
    private fun entryTable(header: ByteArray): EntryTable? {
        val bb = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
        val entriesOff = bb.getInt(blockAt(ENTRIES_BLOCK))
        val entriesNum = bb.getInt(blockAt(ENTRIES_BLOCK) + 4)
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

    fun unpack(exeFile: File, outDir: File, onProgress: ((Int) -> Unit)? = null): Result<Int> {
        val firstHdrOff = findHeaderOffset(exeFile) ?: return failure(UnpackError.HEADER_NOT_FOUND)

        FileInputStream(exeFile).use { fis ->
            fis.channel.position(firstHdrOff + FIRST_HEADER_BYTES)

            val bis = BufferedInputStream(fis, COPY_BUFFER_BYTES)
            bis.mark(LZMA_PROBE_BYTES)
            val props = ByteArray(LZMA_PROBE_BYTES)
            if (bis.read(props) < LZMA_PROBE_BYTES) return failure(UnpackError.STREAM_TRUNCATED)
            bis.reset()

            val lzmaSkip =
                when (LZMA_PROPS) {
                    props[0] -> 0
                    props[1] -> 1
                    else -> return failure(UnpackError.UNSUPPORTED_COMPRESSION)
                }
            repeat(lzmaSkip) { bis.read() }

            val propByte = bis.read()
            val dictBytes = ByteArray(DICT_SIZE_BYTES)
            if (bis.read(dictBytes) != DICT_SIZE_BYTES) return failure(UnpackError.STREAM_TRUNCATED)
            val dictSize = ByteBuffer.wrap(dictBytes).order(ByteOrder.LITTLE_ENDIAN).int

            val lzma = LZMAInputStream(bis, -1L, propByte.toByte(), dictSize)
            val dis = DataInputStream(BufferedInputStream(lzma, COPY_BUFFER_BYTES))

            val hdrLen = Integer.reverseBytes(dis.readInt())
            if (hdrLen !in COMMON_HEADER_BYTES..MAX_HEADER_BYTES) return failure(UnpackError.INVALID_HEADER_SIZE)
            val hdr = ByteArray(hdrLen)
            dis.readFully(hdr)

            val table = entryTable(hdr) ?: return failure(UnpackError.INVALID_ENTRY_TABLE)
            val items = parseItems(hdr, table)
            if (items.isEmpty()) return failure(UnpackError.INVALID_HEADER_SIZE)

            // Solid stream cursor starts at 0 right after the NSIS header
            var cursor = 0L
            var extracted = 0
            val copyBuf = ByteArray(COPY_BUFFER_BYTES)

            for (item in items) {
                if (item.dataOffset < cursor) continue
                while (cursor < item.dataOffset) {
                    val toSkip = (item.dataOffset - cursor).coerceAtMost(copyBuf.size.toLong()).toInt()
                    val r = dis.read(copyBuf, 0, toSkip)
                    if (r < 0) return Result.success(extracted)
                    cursor += r
                }
                val fileSize = Integer.reverseBytes(dis.readInt()).toLong() and U32_MASK
                cursor += 4L
                if (fileSize > MAX_FILE_BYTES) return failure(UnpackError.FILE_TOO_LARGE)

                val outFile = File(outDir, item.path)
                outFile.parentFile?.mkdirs()
                FileOutputStream(outFile).use { fos ->
                    var rem = fileSize
                    while (rem > 0L) {
                        val chunk = rem.coerceAtMost(copyBuf.size.toLong()).toInt()
                        val r = dis.read(copyBuf, 0, chunk)
                        if (r < 0) break
                        fos.write(copyBuf, 0, r)
                        cursor += r
                        rem -= r
                    }
                }
                extracted++
                if (extracted % PROGRESS_EVERY_FILES == 0) {
                    onProgress?.invoke(extracted)
                }
            }

            return Result.success(extracted)
        }
    }
}
