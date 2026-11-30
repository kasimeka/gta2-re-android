package com.gta2.android.common

// Two floats in one Long, so a pair crosses threads in one write and passes through touch code without allocating.
private const val HIGH_SHIFT = Int.SIZE_BITS
private const val LOW_MASK = 0xFFFF_FFFFL

internal fun packFloats(high: Float, low: Float): Long =
    (high.toRawBits().toLong() shl HIGH_SHIFT) or (low.toRawBits().toLong() and LOW_MASK)

internal fun highFloat(bits: Long): Float = Float.fromBits((bits ushr HIGH_SHIFT).toInt())

internal fun lowFloat(bits: Long): Float = Float.fromBits(bits.toInt())
