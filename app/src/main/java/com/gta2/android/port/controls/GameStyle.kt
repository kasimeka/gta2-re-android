package com.gta2.android.port.controls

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
@Suppress("LongParameterList") // one field per STY chunk the controls read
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
        val entry = number * SPRITE_ENTRY_BYTES
        if (number < 0 || entry + SPRITE_ENTRY_USED > sprx.limit()) return null
        val w = unsigned(sprx.get(entry + SPRITE_W))
        val h = unsigned(sprx.get(entry + SPRITE_H))
        val ptr = sprx.getInt(entry)
        val inFile =
            w > 0 &&
                h > 0 &&
                ptr >= 0 &&
                ptr.toLong() + (h - 1) * SPRG_PAGE_WIDTH.toLong() + w <= sprg.size &&
                number + spritePaletteBase in palx.indices
        return if (inFile) {
            val physical = palx[number + spritePaletteBase].toInt() and SHORT_MASK
            val pixels =
                IntArray(w * h) { i -> colour(physical, unsigned(sprg[ptr + (i / w) * SPRG_PAGE_WIDTH + i % w])) }
            Bitmap.createBitmap(pixels, w, h, Bitmap.Config.ARGB_8888)
        } else {
            null
        }
    }

    /** The glyph sprite for [ch] in [font]; fonts start at '!' like the game's text code expects. */
    fun glyph(font: Int, ch: Char): Bitmap? =
        if (font !in fontBases.indices || ch < FIRST_CHAR) null
        else sprite(spriteBase(FONT_SPRITES) + fontBases[font] + (ch - FIRST_CHAR))

    // Physical palettes are 256 BGRA colours stored as a column in 64K pages of 64 palettes; colour 0 is transparent.
    private fun colour(physical: Int, index: Int): Int {
        val off =
            (physical / PALETTES_PER_PAGE) * PALETTE_PAGE_BYTES +
                (index * PALETTES_PER_PAGE + physical % PALETTES_PER_PAGE) * BGRA_BYTES
        return if (index == 0 || off + BGRA_BYTES > ppal.limit()) {
            0
        } else {
            argb(unsigned(ppal.get(off + 2)), unsigned(ppal.get(off + 1)), unsigned(ppal.get(off)))
        }
    }

    companion object {
        private const val FIRST_CHAR = '!'
        // SPRX entries: the sprite's offset in SPRG (4 bytes), its width and height (a byte each), 2 bytes unused.
        private const val SPRITE_ENTRY_BYTES = 8
        private const val SPRITE_W = 4
        private const val SPRITE_H = 5
        private const val SPRITE_ENTRY_USED = 6
        // SPRG is laid out in pages 256 pixels wide.
        private const val SPRG_PAGE_WIDTH = 256
        private const val FONT_SPRITES = 5
        private const val PALETTES_PER_PAGE = 64
        private const val PALETTE_PAGE_BYTES = 65536
        private const val BGRA_BYTES = 4
        private const val CHUNK_NAME_BYTES = 4
        private const val CHUNK_HEADER_BYTES = 8
        private const val FILE_HEADER_BYTES = 6
        private const val PALB_ENTRIES = 8
        private const val SPRB_ENTRIES = 6
        private const val FONB_BASES = 2
        private val NEEDED = setOf("PALX", "PPAL", "PALB", "SPRG", "SPRX", "SPRB", "FONB")
        // The released styles' largest chunks (tiles, sprite graphics) are a few megabytes.
        private const val MAX_CHUNK_BYTES = 16 * 1024 * 1024

        fun load(file: File): Result<StyFile> = runCatching {
            val chunks = RandomAccessFile(file, "r").use { readChunks(it) }
            fun chunk(name: String) = ByteBuffer.wrap(chunks.getValue(name)).order(ByteOrder.LITTLE_ENDIAN)
            val palx = chunk("PALX").asShortBuffer().let { buf -> ShortArray(buf.remaining()).also(buf::get) }
            val palb = cumulative(chunk("PALB"), 0, PALB_ENTRIES)
            val sprb = cumulative(chunk("SPRB"), 0, SPRB_ENTRIES)
            val fonb = chunk("FONB")
            val fonts = cumulative(fonb, FONB_BASES, fonb.getShort(0).toInt() and SHORT_MASK)
            StyFile(palx, chunk("PPAL"), palb[1], chunks.getValue("SPRG"), chunk("SPRX"), sprb, fonts)
        }

        // Header "GBST" + version, then named chunks; only the ones listed in NEEDED are read (tiles are skipped).
        private fun readChunks(raf: RandomAccessFile): Map<String, ByteArray> {
            val header = ByteArray(FILE_HEADER_BYTES).also(raf::readFully)
            require(String(header, 0, CHUNK_NAME_BYTES, Charsets.US_ASCII) == "GBST") { "not a GTA2 style file" }
            val out = HashMap<String, ByteArray>()
            val chunkHeader = ByteArray(CHUNK_HEADER_BYTES)
            while (raf.filePointer + CHUNK_HEADER_BYTES <= raf.length()) {
                raf.readFully(chunkHeader)
                val name = String(chunkHeader, 0, CHUNK_NAME_BYTES, Charsets.US_ASCII)
                val size =
                    ByteBuffer.wrap(chunkHeader, CHUNK_NAME_BYTES, CHUNK_NAME_BYTES).order(ByteOrder.LITTLE_ENDIAN).int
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
            return IntArray(n) { i ->
                total.also { total += buf.getShort(offset + i * Short.SIZE_BYTES).toInt() and SHORT_MASK }
            }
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

    private fun advance(ch: Char, scale: Float): Float = ((glyph(ch) ?: glyph('I'))?.width ?: FALLBACK_ADVANCE) * scale

    // Width of [text] with capitals capHeight pixels tall, the font's own size.
    private fun naturalWidth(text: String): Float {
        var width = 0f
        for (ch in text) width += advance(ch, 1f)
        return width
    }

    /** Draws [text] centred in [bounds], as large as fits: capitals at most its height, the whole at most its width. */
    fun drawFitted(canvas: Canvas, text: String, bounds: RectF, alpha: Int) {
        val cap = capHeight ?: return
        val cx = bounds.centerX()
        val cy = bounds.centerY()
        val maxWidth = bounds.width()
        val maxHeight = bounds.height()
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
private const val FALLBACK_ADVANCE = 4

private const val BYTE_MASK = 0xFF
private const val SHORT_MASK = 0xFFFF
private const val ALPHA_SHIFT = 24
private const val RED_SHIFT = 16
private const val GREEN_SHIFT = 8

internal fun unsigned(b: Byte): Int = b.toInt() and BYTE_MASK

internal fun isInked(argb: Int): Boolean = argb ushr ALPHA_SHIFT != 0

internal fun argb(r: Int, g: Int, b: Int): Int =
    (BYTE_MASK shl ALPHA_SHIFT) or (r shl RED_SHIFT) or (g shl GREEN_SHIFT) or b

internal fun pixelsOf(sprite: Bitmap): IntArray =
    IntArray(sprite.width * sprite.height).also {
        sprite.getPixels(it, 0, sprite.width, 0, 0, sprite.width, sprite.height)
    }

private fun hasInk(sprite: Bitmap): Boolean = pixelsOf(sprite).any(::isInked)

// A '+' with the font's own stroke: the dash, and the dash turned a quarter about its centre. Where the two
// overlap, the brighter pixel wins, so the fill runs through the crossing instead of the outline.
private fun plusFromDash(dash: Bitmap): Bitmap {
    val w = dash.width
    val h = dash.height
    val src = pixelsOf(dash)
    val inked = src.indices.filter { isInked(src[it]) }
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
        if (!isInked(out[o]) || luma(src[i]) > luma(out[o])) out[o] = src[i]
    }
    return Bitmap.createBitmap(out, w, h, Bitmap.Config.ARGB_8888)
}

// Rec. 601 luma weights, in thousandths.
private const val LUMA_R = 299
private const val LUMA_G = 587
private const val LUMA_B = 114
private const val LUMA_SCALE = 1000

internal fun luma(argb: Int): Int =
    (LUMA_R * ((argb shr RED_SHIFT) and BYTE_MASK) +
        LUMA_G * ((argb shr GREEN_SHIFT) and BYTE_MASK) +
        LUMA_B * (argb and BYTE_MASK)) / LUMA_SCALE

/**
 * Gives a sprite the look of the text font: its bright shades mapped by rank onto [fills] (dark to light), everything
 * else and a new one-pixel border in [outline].
 */
internal fun inFontColours(sprite: Bitmap, fills: List<Int>, outline: Int): Bitmap {
    val w = sprite.width + 2
    val h = sprite.height + 2
    val src = pixelsOf(sprite)
    val mapping = fillsByRank(src, fills)
    val out = IntArray(w * h)
    for (y in 0 until sprite.height) {
        for (x in 0 until sprite.width) {
            val p = src[y * sprite.width + x]
            if (isInked(p)) out[(y + 1) * w + x + 1] = mapping[p] ?: outline
        }
    }
    val inked = out.copyOf()
    for (i in out.indices) {
        if (inked[i] == 0 && touchesInk(inked, i, w)) out[i] = outline
    }
    return Bitmap.createBitmap(out, w, h, Bitmap.Config.ARGB_8888)
}

// The bright shades of [src], dark to light, each mapped onto [fills] by its rank.
private fun fillsByRank(src: IntArray, fills: List<Int>): Map<Int, Int> {
    val brights = src.filter { isInked(it) && luma(it) > DARK }.distinct().sortedBy(::luma)
    return brights.withIndex().associate { (i, c) ->
        c to fills[if (brights.size == 1) fills.lastIndex else i * fills.lastIndex / (brights.size - 1)]
    }
}

// Whether pixel [i] of a [w]-wide image has an inked neighbour left, right, above or below.
private fun touchesInk(inked: IntArray, i: Int, w: Int): Boolean {
    val x = i % w
    val y = i / w
    val h = inked.size / w
    return (x > 0 && inked[i - 1] != 0) ||
        (x < w - 1 && inked[i + 1] != 0) ||
        (y > 0 && inked[i - w] != 0) ||
        (y < h - 1 && inked[i + w] != 0)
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
            val glyph = sty.glyph(TEXT_FONT, 'A')?.let(::pixelsOf)?.filter(::isInked).orEmpty()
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
