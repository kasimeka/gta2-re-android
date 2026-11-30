package com.gta2.android.gamedataimport

import org.tukaani.xz.LZMAInputStream
import java.io.BufferedInputStream
import java.io.DataInputStream
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * Lightweight NSIS-3 Solid LZMA unpacker for gtamp.com's gta2-installer.exe.
 */
enum class UnpackError {
    HEADER_NOT_FOUND,
    STREAM_TRUNCATED,
    UNSUPPORTED_COMPRESSION,
    INVALID_HEADER_SIZE,
    INVALID_ENTRY_TABLE,
    FILE_TOO_LARGE
}

object NsisUnpacker {

    private val NSIS_SIG = byteArrayOf(
        0xEF.toByte(), 0xBE.toByte(), 0xAD.toByte(), 0xDE.toByte(),
        'N'.code.toByte(), 'u'.code.toByte(), 'l'.code.toByte(), 'l'.code.toByte(),
        's'.code.toByte(), 'o'.code.toByte(), 'f'.code.toByte(), 't'.code.toByte(),
        'I'.code.toByte(), 'n'.code.toByte(), 's'.code.toByte(), 't'.code.toByte()
    )

    private const val EW_CREATEDIR = 11
    private const val EW_EXTRACTFILE = 20

    // flags, then eight blocks of (offset, count)
    private const val COMMON_HEADER_BYTES = 4 + 8 * 8
    private const val ENTRY_BYTES = 28
    private const val MAX_HEADER_BYTES = 16 * 1024 * 1024
    private const val MAX_ENTRIES = 65_536
    // GTA2's largest data files (the audio banks and movies) are tens of megabytes.
    private const val MAX_FILE_BYTES = 512L * 1024 * 1024

    fun isNsisInstaller(file: File): Boolean = findHeaderOffset(file) >= 0L

    private fun findHeaderOffset(file: File): Long {
        val len = file.length().coerceAtMost(512L * 1024L).toInt()
        if (len < 32) return -1L
        val buf = ByteArray(len)
        FileInputStream(file).use { it.read(buf) }
        outer@ for (i in 4..(buf.size - NSIS_SIG.size - 8)) {
            for (j in NSIS_SIG.indices) {
                if (buf[i + j] != NSIS_SIG[j]) continue@outer
            }
            return (i - 4).toLong()
        }
        return -1L
    }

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

    fun unpack(exeFile: File, outDir: File, onProgress: ((Int) -> Unit)? = null): Result<Int> {
        val firstHdrOff = findHeaderOffset(exeFile)
        if (firstHdrOff < 0L) return Result.failure(IllegalStateException(UnpackError.HEADER_NOT_FOUND.name))

        FileInputStream(exeFile).use { fis ->
            val streamOff = firstHdrOff + 28L
            var skipped = 0L
            while (skipped < streamOff) {
                val n = fis.skip(streamOff - skipped)
                if (n <= 0L) return Result.failure(IllegalStateException(UnpackError.STREAM_TRUNCATED.name))
                skipped += n
            }

            val bis = BufferedInputStream(fis, 64 * 1024)
            bis.mark(16)
            val props = ByteArray(6)
            if (bis.read(props) < 6) return Result.failure(IllegalStateException(UnpackError.STREAM_TRUNCATED.name))
            bis.reset()

            val lzmaSkip = when {
                props[0] == 0x5D.toByte() -> 0
                props[1] == 0x5D.toByte() -> 1
                else -> return Result.failure(IllegalStateException(UnpackError.UNSUPPORTED_COMPRESSION.name))
            }
            if (lzmaSkip == 1) bis.read()

            val propByte = bis.read()
            val dictBytes = ByteArray(4)
            if (bis.read(dictBytes) != 4) return Result.failure(IllegalStateException(UnpackError.STREAM_TRUNCATED.name))
            val dictSize = ByteBuffer.wrap(dictBytes).order(ByteOrder.LITTLE_ENDIAN).int

            val lzma = LZMAInputStream(bis, -1L, propByte.toByte(), dictSize)
            val dis = DataInputStream(BufferedInputStream(lzma, 64 * 1024))

            val hdrLen = Integer.reverseBytes(dis.readInt())
            if (hdrLen < COMMON_HEADER_BYTES || hdrLen > MAX_HEADER_BYTES) return Result.failure(IllegalStateException(UnpackError.INVALID_HEADER_SIZE.name))
            val hdr = ByteArray(hdrLen)
            dis.readFully(hdr)

            val bb = ByteBuffer.wrap(hdr).order(ByteOrder.LITTLE_ENDIAN)
            // NSIS CommonHeader: flags(4), blocks[8] each (offset:4, num:4)
            // Block 2 = entries, Block 3 = strings
            val entriesOff = bb.getInt(4 + 2 * 8)
            val entriesNum = bb.getInt(4 + 2 * 8 + 4)
            val stringsOff = bb.getInt(4 + 3 * 8)
            if (entriesNum !in 0..MAX_ENTRIES || entriesOff < 0 || entriesOff.toLong() + entriesNum.toLong() * ENTRY_BYTES > hdrLen ||
                stringsOff !in 0 until hdrLen
            ) {
                return Result.failure(IllegalStateException(UnpackError.INVALID_ENTRY_TABLE.name))
            }
            val stringsEnd = bb.getInt(4 + 4 * 8).let { if (it in (stringsOff + 1)..hdrLen) it else hdrLen }
            val strings = hdr.copyOfRange(stringsOff, stringsEnd)

            data class ExtractItem(val dataOffset: Long, val relPath: String)
            val items = mutableListOf<ExtractItem>()
            var curSubDir = ""

            for (idx in 0 until entriesNum) {
                val eOff = entriesOff + idx * ENTRY_BYTES
                val which = bb.getInt(eOff)
                val p0 = bb.getInt(eOff + 4)
                val p1 = bb.getInt(eOff + 8)
                val p2 = bb.getInt(eOff + 12)
                when (which) {
                    EW_CREATEDIR -> {
                        if (p1 != 0) {
                            val raw = readNsisString(strings, p0).replace('\\', '/').trim('/')
                            curSubDir = raw
                        }
                    }
                    EW_EXTRACTFILE -> {
                        val name = readNsisString(strings, p1).replace('\\', '/').trim('/')
                        if (name.isNotEmpty() && !name.contains("..")) {
                            val rel = if (curSubDir.isNotEmpty()) "$curSubDir/$name" else name
                            if (rel.startsWith("data/", ignoreCase = true)) {
                                items.add(ExtractItem(p2.toLong() and 0xFFFFFFFFL, rel))
                            }
                        }
                    }
                }
            }

            if (items.isEmpty()) return Result.failure(IllegalStateException(UnpackError.INVALID_HEADER_SIZE.name))
            items.sortBy { it.dataOffset }

            // Solid stream cursor starts at 0 right after the NSIS header
            var cursor = 0L
            var extracted = 0
            val copyBuf = ByteArray(64 * 1024)

            for (item in items) {
                if (item.dataOffset < cursor) continue
                while (cursor < item.dataOffset) {
                    val toSkip = (item.dataOffset - cursor).coerceAtMost(copyBuf.size.toLong()).toInt()
                    val r = dis.read(copyBuf, 0, toSkip)
                    if (r < 0) return Result.success(extracted)
                    cursor += r
                }
                val fileSize = Integer.reverseBytes(dis.readInt()).toLong() and 0xFFFFFFFFL
                cursor += 4L
                if (fileSize > MAX_FILE_BYTES) return Result.failure(IllegalStateException(UnpackError.FILE_TOO_LARGE.name))

                val outFile = File(outDir, item.relPath)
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
                if (extracted % 10 == 0) {
                    onProgress?.invoke(extracted)
                }
            }

            return Result.success(extracted)
        }
    }
}
