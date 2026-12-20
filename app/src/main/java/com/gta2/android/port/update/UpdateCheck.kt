package com.gta2.android.port.update

import android.app.Activity
import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.os.Handler
import android.os.Looper
import androidx.core.content.edit
import androidx.core.net.toUri
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URI
import java.net.URL
import java.util.concurrent.TimeUnit
import org.json.JSONArray
import org.json.JSONException

internal object UpdateCheck {
    private const val RELEASES_URL = "https://api.github.com/repos/kasimeka/gta2-re-android/releases"
    private const val MAX_REDIRECTS = 5
    private const val CONNECT_TIMEOUT_MS = 15_000
    private const val READ_TIMEOUT_MS = 30_000
    private const val MAX_CHANGES = 10
    private const val MAX_NOTES_CHARS = 8_000
    private const val HTTP_SUCCESS_MIN = 200
    private const val HTTP_SUCCESS_MAX = 299
    private const val HTTP_TOO_MANY_REQUESTS = 429
    private const val MAX_RATE_LIMIT_WAIT_MINUTES = 120L

    data class Version(val major: Int, val minor: Int, val patch: Int) : Comparable<Version> {
        override fun compareTo(other: Version): Int =
            compareValuesBy(this, other, { it.major }, { it.minor }, { it.patch })

        override fun toString(): String = "$major.$minor.$patch"

        companion object {
            private val PATTERN = Regex("""v?(\d+)\.(\d+)\.(\d+)""")

            fun parse(tag: String): Version? {
                val match = PATTERN.find(tag) ?: return null
                val (major, minor, patch) = match.destructured
                return Version(major.toInt(), minor.toInt(), patch.toInt())
            }
        }
    }

    /** What one release changed, as its notes on GitHub say. */
    data class Change(val version: Version, val notes: String, val pageUrl: String)

    /** The newest release with an APK, and the changes of every release newer than this one, newest first. */
    data class Release(
        val version: Version,
        val name: String,
        val downloadUrl: String,
        val pageUrl: String,
        val changes: List<Change>,
    )

    sealed interface Result {
        data object UpToDate : Result

        data class Available(val release: Release) : Result

        data class Failed(val message: String) : Result
    }

    private class CheckException(message: String, cause: Throwable? = null) : Exception(message, cause)

    fun check(context: Context): Result {
        val current = Version.parse(currentVersionName(context))
        return try {
            val latest = fetchLatestRelease(context)
            if (current == null || latest.version <= current) Result.UpToDate else Result.Available(latest)
        } catch (e: CheckException) {
            Result.Failed(e.message ?: context.getString(com.gta2.android.R.string.update_check_failed))
        } catch (_: Exception) {
            Result.Failed(context.getString(com.gta2.android.R.string.update_check_failed))
        }
    }

    fun currentVersionName(context: Context): String {
        val info =
            if (android.os.Build.VERSION.SDK_INT >= 33) {
                context.packageManager.getPackageInfo(
                    context.packageName,
                    android.content.pm.PackageManager.PackageInfoFlags.of(0),
                )
            } else {
                @Suppress("DEPRECATION") context.packageManager.getPackageInfo(context.packageName, 0)
            }
        return info.versionName.orEmpty()
    }

    private const val PREFS = "update_check"
    private const val KEY_LAST_PROMPTED = "last_prompted_version"
    private const val KEY_LAST_CHECKED_AT = "last_checked_at_ms"
    private val CHECK_INTERVAL_MS = TimeUnit.HOURS.toMillis(12)

    fun maybeNotifyOnLaunch(activity: Activity) {
        val appContext = activity.applicationContext
        val prefs = appContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        val now = System.currentTimeMillis()
        val lastChecked = prefs.getLong(KEY_LAST_CHECKED_AT, 0L)
        if (now - lastChecked < CHECK_INTERVAL_MS) return
        Thread {
                val result = check(appContext)
                prefs.edit { putLong(KEY_LAST_CHECKED_AT, System.currentTimeMillis()) }
                val release = (result as? Result.Available)?.release ?: return@Thread
                val lastPrompted = prefs.getString(KEY_LAST_PROMPTED, null)
                if (lastPrompted == release.version.toString()) return@Thread
                Handler(Looper.getMainLooper()).post {
                    if (activity.isFinishing || activity.isDestroyed) return@post
                    showLaunchDialog(activity, release, prefs)
                }
            }
            .start()
    }

    private fun showLaunchDialog(activity: Activity, release: Release, prefs: android.content.SharedPreferences) {
        prefs.edit { putString(KEY_LAST_PROMPTED, release.version.toString()) }
        val notes =
            release.changes
                .mapNotNull { it.notes.takeIf(String::isNotBlank) }
                .joinToString("\n\n")
                .ifBlank { release.pageUrl }
        AlertDialog.Builder(activity)
            .setTitle(activity.getString(com.gta2.android.R.string.update_available_title, release.version.toString()))
            .setMessage(notes)
            .setPositiveButton(com.gta2.android.R.string.update_download) { _, _ ->
                openUrl(activity, release.downloadUrl)
            }
            .setNeutralButton(com.gta2.android.R.string.update_release_page) { _, _ ->
                openUrl(activity, release.pageUrl)
            }
            .setNegativeButton(com.gta2.android.R.string.close, null)
            .show()
    }

    private fun openUrl(context: Context, url: String) {
        runCatching {
            context.startActivity(Intent(Intent.ACTION_VIEW, url.toUri()))
        }
    }

    private fun fetchLatestRelease(context: Context): Release {
        val body = fetchReleaseListBody(context)
        val releases = decodeReleases(body, context)
        return offerFrom(releases, Version.parse(currentVersionName(context)))
            ?: throw CheckException(context.getString(com.gta2.android.R.string.update_check_no_release))
    }

    private fun fetchReleaseListBody(context: Context): String =
        try {
            get(RELEASES_URL).use { bodyOf(it, context) }
        } catch (e: CheckException) {
            throw e
        } catch (e: IOException) {
            throw CheckException(context.getString(com.gta2.android.R.string.update_check_offline), e)
        }

    private fun bodyOf(response: HttpResponse, context: Context): String {
        if (isSuccess(response.code)) return response.body
        val message =
            if (response.code == HttpURLConnection.HTTP_FORBIDDEN || response.code == HTTP_TOO_MANY_REQUESTS) {
                rateLimitMessage(response, context)
            } else {
                context.getString(com.gta2.android.R.string.update_check_http_error, response.code)
            }
        throw CheckException(message)
    }

    private fun isSuccess(code: Int): Boolean = code in HTTP_SUCCESS_MIN..HTTP_SUCCESS_MAX

    private fun rateLimitMessage(response: HttpResponse, context: Context): String {
        val minutes =
            response.header("X-RateLimit-Reset")?.toLongOrNull()?.let { resetSeconds ->
                val waitMs = java.util.concurrent.TimeUnit.SECONDS.toMillis(resetSeconds) - System.currentTimeMillis()
                java.util.concurrent.TimeUnit.MILLISECONDS.toMinutes(waitMs)
            }
        return if (minutes != null && minutes in 1L..MAX_RATE_LIMIT_WAIT_MINUTES) {
            context.getString(com.gta2.android.R.string.update_check_rate_limited_minutes, minutes)
        } else {
            context.getString(com.gta2.android.R.string.update_check_rate_limited)
        }
    }

    private fun decodeReleases(body: String, context: Context): List<GitHubRelease> =
        try {
            val array = JSONArray(body)
            List(array.length()) { i -> array.getJSONObject(i) }
                .filterNot { it.optBoolean("draft") || it.optBoolean("prerelease") }
                .map { obj ->
                    val assetsJson = obj.optJSONArray("assets") ?: JSONArray()
                    val assets =
                        List(assetsJson.length()) { j ->
                            val a = assetsJson.getJSONObject(j)
                            GitHubAsset(
                                name = a.optString("name"),
                                downloadUrl = a.optString("browser_download_url"),
                                size = a.optLong("size", 0L),
                            )
                        }
                    GitHubRelease(
                        tagName = obj.optString("tag_name"),
                        body = obj.optString("body", ""),
                        htmlUrl = obj.optString("html_url", ""),
                        assets = assets,
                    )
                }
        } catch (e: JSONException) {
            throw CheckException(context.getString(com.gta2.android.R.string.update_check_failed), e)
        }

    private data class GitHubRelease(
        val tagName: String,
        val body: String,
        val htmlUrl: String,
        val assets: List<GitHubAsset>,
    )

    private data class GitHubAsset(val name: String, val downloadUrl: String, val size: Long)

    private data class ReleaseCandidate(val version: Version, val release: Release)

    private fun offerFrom(releases: List<GitHubRelease>, installed: Version?): Release? {
        val candidates = releases.mapNotNull(::installable)
        val newest = candidates.maxByOrNull { it.version } ?: return null
        val changes =
            releases
                .mapNotNull { release -> Version.parse(release.tagName)?.let { it to release } }
                .filter { (version, _) ->
                    version <= newest.version &&
                        (if (installed == null) version == newest.version else version > installed)
                }
                .sortedByDescending { (version, _) -> version }
                .take(MAX_CHANGES)
                .map { (version, release) ->
                    Change(version, release.body.trim().take(MAX_NOTES_CHARS), release.htmlUrl)
                }
        return newest.release.copy(changes = changes)
    }

    private fun installable(release: GitHubRelease): ReleaseCandidate? {
        val version = Version.parse(release.tagName) ?: return null
        val asset =
            release.assets.firstOrNull { it.name.endsWith(".apk") && !it.name.contains("debug") }
                ?: release.assets.firstOrNull { it.name.endsWith(".apk") }
                ?: return null
        return ReleaseCandidate(
            version,
            Release(
                version = version,
                name = asset.name,
                downloadUrl = asset.downloadUrl,
                pageUrl = release.htmlUrl,
                changes = emptyList(),
            ),
        )
    }

    private data class Response(val code: Int, val body: String, val headers: Map<String, List<String>>) {
        fun header(name: String): String? =
            headers.entries.firstOrNull { it.key.equals(name, ignoreCase = true) }?.value?.firstOrNull()
    }

    private fun get(url: String): HttpResponse {
        var current = url
        repeat(MAX_REDIRECTS + 1) {
            val conn =
                (URL(current).openConnection() as HttpURLConnection).apply {
                    requestMethod = "GET"
                    instanceFollowRedirects = false
                    connectTimeout = CONNECT_TIMEOUT_MS
                    readTimeout = READ_TIMEOUT_MS
                    setRequestProperty("Accept", "application/vnd.github+json")
                    setRequestProperty("User-Agent", "gta2-android-update-check")
                }
            val code =
                try {
                    conn.responseCode
                } catch (e: IOException) {
                    conn.disconnect()
                    throw e
                }
            val location = conn.getHeaderField("Location")
            val headers = conn.headerFields.filterKeys { it != null }.mapKeys { it.key!! }
            val redirect = code in REDIRECT_CODES
            val stream = if (isSuccess(code)) conn.inputStream else conn.errorStream
            val body = stream?.bufferedReader(Charsets.UTF_8)?.use { it.readText() }.orEmpty()
            conn.disconnect()
            if (!redirect) return HttpResponse(Response(code, body, headers))
            current = resolveRedirect(current, location)
        }
        throw IOException("too many redirects")
    }

    private fun resolveRedirect(current: String, location: String?): String {
        if (location.isNullOrBlank()) throw IOException("redirect without Location")
        return URI(current).resolve(location).toString()
    }

    private class HttpResponse(private val response: Response) : AutoCloseable {
        val code: Int
            get() = response.code

        val body: String
            get() = response.body

        fun header(name: String): String? = response.header(name)

        override fun close() = Unit
    }

    private const val HTTP_TEMPORARY_REDIRECT = 307
    private const val HTTP_PERMANENT_REDIRECT = 308

    private val REDIRECT_CODES =
        setOf(
            HttpURLConnection.HTTP_MOVED_PERM,
            HttpURLConnection.HTTP_MOVED_TEMP,
            HttpURLConnection.HTTP_SEE_OTHER,
            HTTP_TEMPORARY_REDIRECT,
            HTTP_PERMANENT_REDIRECT,
        )
}
