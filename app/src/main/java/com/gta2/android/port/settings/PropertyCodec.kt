package com.gta2.android.port.settings

import java.util.Properties

/** One setting of an [R] (the game's settings or a mod's), kept in the settings file under [key]. */
internal class PropertyCodec<R, T>(
    val key: String,
    val get: (R) -> T,
    val set: (R, T) -> R,
    val encode: (T) -> String,
    val decode: (String) -> Result<T>,
) {
    /** [current] with this key's value from [props]: unchanged when it has none, a failure when it cannot be read. */
    fun read(props: Properties, current: R): Result<R> {
        val raw = props.getProperty(key) ?: return Result.success(current)
        return decode(raw).map { set(current, it) }
    }

    fun write(value: R, props: Properties) {
        props.setProperty(key, encode(get(value)))
    }
}

/** [initial] with each of [codecs]' values from [props], and why those that could not be read kept theirs. */
internal fun <R> readAll(codecs: List<PropertyCodec<R, *>>, props: Properties, initial: R): Pair<R, List<String>> =
    codecs.fold(initial to emptyList()) { (value, errors), codec ->
        codec
            .read(props, value)
            .fold(onSuccess = { it to errors }, onFailure = { value to (errors + (it.message ?: codec.key)) })
    }

/** The codecs for an [R]'s booleans, numbers and enums. */
internal class CodecsFor<R> {
    fun bool(key: String, get: (R) -> Boolean, set: (R, Boolean) -> R) =
        PropertyCodec(
            key = key,
            get = get,
            set = set,
            encode = { it.toString() },
            decode = { raw ->
                when (raw.lowercase()) {
                    "true" -> Result.success(true)
                    "false" -> Result.success(false)
                    else -> Result.failure(IllegalArgumentException("$key: invalid boolean '$raw'"))
                }
            },
        )

    fun int(key: String, get: (R) -> Int, set: (R, Int) -> R) =
        PropertyCodec(
            key = key,
            get = get,
            set = set,
            encode = { it.toString() },
            decode = { raw ->
                raw.toIntOrNull()?.let { Result.success(it) }
                    ?: Result.failure(IllegalArgumentException("$key: invalid int '$raw'"))
            },
        )

    /** An enum stored by its numeric id. */
    fun <T> id(key: String, get: (R) -> T, set: (R, T) -> R, idOf: (T) -> Int, fromId: (Int) -> T?) =
        PropertyCodec(
            key = key,
            get = get,
            set = set,
            encode = { idOf(it).toString() },
            decode = { raw ->
                val id =
                    raw.toIntOrNull()
                        ?: return@PropertyCodec Result.failure(IllegalArgumentException("$key: invalid id '$raw'"))
                fromId(id)?.let { Result.success(it) }
                    ?: Result.failure(IllegalArgumentException("$key: unknown id $id"))
            },
        )
}
