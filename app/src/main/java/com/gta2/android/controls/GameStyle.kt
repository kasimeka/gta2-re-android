package com.gta2.android.controls

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.min

/**
 * Sprites and fonts read from one of the player's own GTA2 style files, so the touch controls can use the game's
 * lettering and HUD graphics without shipping any of them. Format: DMA Design's "GBH Style Format"
 * (https://gtamp.com/gta2/gta2-style-sty-graphics-file-format/).
 */
class StyFile
private constructor(
    private val palx: ShortArray,
    private val ppal: ByteBuffer,
    private val spritePaletteBase: Int,
    private val sprg: ByteArray,
    private val sprx: ByteBuffer,
    private val spriteBases: IntArray,
    private val fontBases: IntArray,
) {
    /** Base sprite number of a sprite type: 0 car, 1 ped, 2 code object, 3 map object, 4 user (HUD), 5 font. */
    fun spriteBase(type: Int): Int = spriteBases[type]

    fun sprite(number: Int): Bitmap? {
        if (number < 0 || number * 8 + 6 > sprx.limit()) return null
        val ptr = sprx.getInt(number * 8)
        val w = sprx.get(number * 8 + 4).toInt() and 0xFF
        val h = sprx.get(number * 8 + 5).toInt() and 0xFF
        if (w == 0 || h == 0) return null
        if (ptr < 0 || ptr.toLong() + (h - 1) * 256L + w > sprg.size || number + spritePaletteBase !in palx.indices)
            return null
        val physical = palx[number + spritePaletteBase].toInt() and 0xFFFF
        val pixels = IntArray(w * h) { i -> colour(physical, sprg[ptr + (i / w) * 256 + i % w].toInt() and 0xFF) }
        return Bitmap.createBitmap(pixels, w, h, Bitmap.Config.ARGB_8888)
    }

    /** The glyph sprite for [ch] in [font]; fonts start at '!' like the game's text code expects. */
    fun glyph(font: Int, ch: Char): Bitmap? =
        if (font !in fontBases.indices || ch < FIRST_CHAR) null
        else sprite(spriteBase(5) + fontBases[font] + (ch - FIRST_CHAR))

    // Physical palettes are 256 BGRA colours stored as a column in 64K pages of 64 palettes; colour 0 is transparent.
    private fun colour(physical: Int, index: Int): Int {
        if (index == 0) return 0
        val off = (physical / 64) * 65536 + (index * 64 + physical % 64) * 4
        if (off + 3 >= ppal.limit()) return 0
        val b = ppal.get(off).toInt() and 0xFF
        val g = ppal.get(off + 1).toInt() and 0xFF
        val r = ppal.get(off + 2).toInt() and 0xFF
        return (0xFF shl 24) or (r shl 16) or (g shl 8) or b
    }

    companion object {
        private const val FIRST_CHAR = '!'
        private val NEEDED = setOf("PALX", "PPAL", "PALB", "SPRG", "SPRX", "SPRB", "FONB")
        // The released styles' largest chunks (tiles, sprite graphics) are a few megabytes.
        private const val MAX_CHUNK_BYTES = 16 * 1024 * 1024

        fun load(file: File): Result<StyFile> = runCatching {
            val chunks = RandomAccessFile(file, "r").use { readChunks(it) }
            fun chunk(name: String) = ByteBuffer.wrap(chunks.getValue(name)).order(ByteOrder.LITTLE_ENDIAN)
            val palx = chunk("PALX").asShortBuffer().let { buf -> ShortArray(buf.remaining()).also(buf::get) }
            val palb = cumulative(chunk("PALB"), 0, 8)
            val sprb = cumulative(chunk("SPRB"), 0, 6)
            val fonb = chunk("FONB")
            val fonts = cumulative(fonb, 2, fonb.getShort(0).toInt() and 0xFFFF)
            StyFile(palx, chunk("PPAL"), palb[1], chunks.getValue("SPRG"), chunk("SPRX"), sprb, fonts)
        }

        // Header "GBST" + version, then named chunks; only the ones listed in NEEDED are read (tiles are skipped).
        private fun readChunks(raf: RandomAccessFile): Map<String, ByteArray> {
            val header = ByteArray(6).also(raf::readFully)
            require(String(header, 0, 4, Charsets.US_ASCII) == "GBST") { "not a GTA2 style file" }
            val out = HashMap<String, ByteArray>()
            val chunkHeader = ByteArray(8)
            while (raf.filePointer + 8 <= raf.length()) {
                raf.readFully(chunkHeader)
                val name = String(chunkHeader, 0, 4, Charsets.US_ASCII)
                val size = ByteBuffer.wrap(chunkHeader, 4, 4).order(ByteOrder.LITTLE_ENDIAN).int
                require(size >= 0 && size <= raf.length() - raf.filePointer) {
                    "chunk $name runs past the end of the file"
                }
                require(size <= MAX_CHUNK_BYTES) { "chunk $name is larger than $MAX_CHUNK_BYTES bytes" }
                if (name in NEEDED) {
                    out[name] = ByteArray(size).also(raf::readFully)
                } else {
                    raf.seek(raf.filePointer + size)
                }
            }
            require(out.keys.containsAll(NEEDED)) { "style file is missing ${NEEDED - out.keys}" }
            return out
        }

        // The file stores counts; bases are running totals starting at 0.
        private fun cumulative(buf: ByteBuffer, offset: Int, n: Int): IntArray {
            var total = 0
            return IntArray(n) { i -> total.also { total += buf.getShort(offset + i * 2).toInt() and 0xFFFF } }
        }
    }
}

/**
 * Text drawn with one of the game's bitmap fonts in its own colours: nearest-neighbour when enlarged so the pixels stay
 * crisp, filtered when shrunk so strokes don't drop out.
 */
class GameFont(sty: StyFile, font: Int) {
    // Built once, off the UI thread (GameStyle.loadAsync). Fonts keep blank placeholders for characters they lack;
    // font 1's '+' is one, so it is built from its '-'.
    private val glyphs =
        Array(GLYPHS) { code -> sty.glyph(font, code.toChar())?.takeIf(::hasInk) }
            .also { g ->
                if (g['+'.code] == null) g['+'.code] = g['-'.code]?.let(::plusFromDash)
            }
    private val capHeight = sty.glyph(font, 'A')?.height?.toFloat()
    private val paint = Paint().apply { isFilterBitmap = false }
    private val dst = RectF()

    private fun glyph(ch: Char): Bitmap? = if (ch.code < GLYPHS) glyphs[ch.code] else null

    private fun advance(ch: Char, scale: Float): Float = ((glyph(ch) ?: glyph('I'))?.width ?: 4) * scale

    // Width of [text] with capitals capHeight pixels tall, the font's own size.
    private fun naturalWidth(text: String): Float {
        var width = 0f
        for (ch in text) width += advance(ch, 1f)
        return width
    }

    /**
     * Draws [text] centred on ([cx], [cy]) as large as fits: capitals at most [maxHeight] pixels tall, the whole at
     * most [maxWidth] wide.
     */
    fun drawFitted(canvas: Canvas, text: String, cx: Float, cy: Float, maxWidth: Float, maxHeight: Float, alpha: Int) {
        val cap = capHeight ?: return
        val natural = naturalWidth(text)
        val height = min(maxHeight, maxHeight * maxWidth / (natural * maxHeight / cap).coerceAtLeast(1f))
        val scale = height / cap
        var x = cx - natural * scale / 2f
        paint.alpha = alpha
        paint.isFilterBitmap = scale < 1f
        for (ch in text) {
            val g = if (ch == ' ') null else glyph(ch)
            if (g != null) {
                dst.set(x, cy - g.height * scale / 2f, x + g.width * scale, cy + g.height * scale / 2f)
                canvas.drawBitmap(g, null, dst, paint)
            }
            x += advance(ch, scale)
        }
    }
}

// The glyph table covers ASCII, which every touch-control label is written in.
private const val GLYPHS = 128

internal fun pixelsOf(sprite: Bitmap): IntArray =
    IntArray(sprite.width * sprite.height).also {
        sprite.getPixels(it, 0, sprite.width, 0, 0, sprite.width, sprite.height)
    }

private fun hasInk(sprite: Bitmap): Boolean = pixelsOf(sprite).any { it ushr 24 != 0 }

// A '+' with the font's own stroke: the dash, and the dash turned a quarter about its centre. Where the two
// overlap, the brighter pixel wins, so the fill runs through the crossing instead of the outline.
private fun plusFromDash(dash: Bitmap): Bitmap {
    val w = dash.width
    val h = dash.height
    val src = pixelsOf(dash)
    val inked = src.indices.filter { src[it] ushr 24 != 0 }
    val x0 = inked.minOf { it % w }
    val x1 = inked.maxOf { it % w }
    val y0 = inked.minOf { it / w }
    val y1 = inked.maxOf { it / w }
    val out = src.copyOf()
    for (i in inked) {
        // Rotate about the stroke's centre, in doubled coordinates so half-pixel centres stay exact.
        val rx = ((x0 + x1) + (2 * (i / w) - (y0 + y1))) / 2
        val ry = ((y0 + y1) - (2 * (i % w) - (x0 + x1))) / 2
        if (rx !in 0 until w || ry !in 0 until h) continue
        val o = ry * w + rx
        if (out[o] ushr 24 == 0 || luma(src[i]) > luma(out[o])) out[o] = src[i]
    }
    return Bitmap.createBitmap(out, w, h, Bitmap.Config.ARGB_8888)
}

internal fun luma(argb: Int): Int =
    (299 * ((argb shr 16) and 0xFF) + 587 * ((argb shr 8) and 0xFF) + 114 * (argb and 0xFF)) / 1000

/**
 * Gives a sprite the look of the text font: its bright shades mapped by rank onto [fills] (dark to light), everything
 * else and a new one-pixel border in [outline].
 */
internal fun inFontColours(sprite: Bitmap, fills: List<Int>, outline: Int): Bitmap {
    val w = sprite.width + 2
    val h = sprite.height + 2
    val src = pixelsOf(sprite)
    val brights = src.filter { it ushr 24 != 0 && luma(it) > DARK }.distinct().sortedBy(::luma)
    val mapping =
        brights.withIndex().associate { (i, c) ->
            c to fills[if (brights.size == 1) fills.lastIndex else i * fills.lastIndex / (brights.size - 1)]
        }
    val out = IntArray(w * h)
    for (y in 0 until sprite.height) {
        for (x in 0 until sprite.width) {
            val p = src[y * sprite.width + x]
            if (p ushr 24 != 0) out[(y + 1) * w + x + 1] = mapping[p] ?: outline
        }
    }
    val inked = out.copyOf()
    for (i in out.indices) {
        if (inked[i] != 0) continue
        val x = i % w
        val y = i / w
        val touches =
            (x > 0 && inked[i - 1] != 0) ||
                (x < w - 1 && inked[i + 1] != 0) ||
                (y > 0 && inked[i - w] != 0) ||
                (y < h - 1 && inked[i + w] != 0)
        if (touches) out[i] = outline
    }
    return Bitmap.createBitmap(out, w, h, Bitmap.Config.ARGB_8888)
}

private const val DARK = 80

/**
 * The pieces of the in-game HUD the touch controls borrow, from the city style the game uses (bil.sty). Indices were
 * read from the released files.
 */
class GameStyle private constructor(sty: StyFile) {
    /**
     * The lettering of mission briefs, pickups and player stats, the game's most used text font, in its own colours:
     * the shaded gold of the HUD's money with a dark outline.
     */
    val labelFont = GameFont(sty, TEXT_FONT)

    /** The HUD arrow (pointing up) in the text font's gold and outline, placed around the stick. */
    val arrow: Bitmap? =
        sty.sprite(sty.spriteBase(USER) + HUD_ARROW)?.let { arrow ->
            val glyph = sty.glyph(TEXT_FONT, 'A')?.let(::pixelsOf)?.filter { it ushr 24 != 0 }.orEmpty()
            val fills = glyph.filter { luma(it) > DARK }.distinct().sortedBy(::luma).ifEmpty { FALLBACK_GOLD }
            inFontColours(arrow, fills, glyph.minByOrNull(::luma) ?: FALLBACK_OUTLINE)
        }

    /** The glossy red rounded panel of the HUD, used as the face of a pressed button. */
    val pressedFace: Bitmap? = sty.sprite(sty.spriteBase(USER) + RED_PILL)

    companion object {
        private const val USER = 4
        // Hud::SetFontTypes_5D6B00: briefs, pickups and stats use font 1 (non-Japanese).
        private const val TEXT_FONT = 1
        private const val RED_PILL = 134
        private const val HUD_ARROW = 5
        // Font 1's shades, for when its glyphs can't be read.
        private val FALLBACK_GOLD = listOf(0xFF8D7034.toInt(), 0xFFAC9156.toInt(), 0xFFCEC074.toInt())
        private const val FALLBACK_OUTLINE = 0xFF070707.toInt()

        /** Loads from the game folder on a background thread and reports the result through [onLoaded]. */
        fun loadAsync(gameDir: File, onLoaded: (GameStyle) -> Unit) {
            Thread {
                    val file =
                        listOf("data/bil.sty", "DATA/BIL.STY", "data/BIL.STY")
                            .map { File(gameDir, it) }
                            .firstOrNull(File::canRead) ?: return@Thread
                    StyFile.load(file).onSuccess { onLoaded(GameStyle(it)) }
                }
                .start()
        }
    }
}
