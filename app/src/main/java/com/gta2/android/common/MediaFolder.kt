package com.gta2.android.common

import android.content.Context
import java.io.File

/**
 * The app's folder in shared storage, where the player can reach the settings and saves; app storage while shared
 * storage is unavailable.
 */
// externalMediaDirs is deprecated for MediaStore, which only takes media files; saves and settings are not media.
@Suppress("DEPRECATION")
internal fun mediaFolderOf(context: Context): File =
    context.externalMediaDirs.firstOrNull() ?: context.getExternalFilesDir(null) ?: context.filesDir
