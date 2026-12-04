package com.gta2.android.port.gamedataimport

import com.gta2.android.common.NativeLibrary
import java.io.File

/**
 * Why the InstallShield installer could not be unpacked; ids match UnpackError in
 * src/port/gamedataimport/unshield_unpack.h.
 */
enum class InstallShieldError {
    INSTALLER_UNREADABLE,
    CABINETS_TRUNCATED,
    ARCHIVE_UNREADABLE,
    NOTHING_EXTRACTED,
}

/** InstallShield installer unpacking; bound by src/android/port/gamedataimport/gamedataimport_jni.cpp. */
internal object GameDataImportNative {
    init {
        NativeLibrary.load()
    }

    /** The number of files extracted below [outDir]/data, at least one. */
    fun unpackInstaller(exe: File, outDir: File): Result<Int> {
        val outcome = IntArray(1)
        return if (unpackInstaller(exe.absolutePath, outDir.absolutePath, outcome)) {
            Result.success(outcome[0])
        } else {
            Result.failure(IllegalStateException(InstallShieldError.entries[outcome[0]].name))
        }
    }

    // True with the file count in outcome[0], or false with an InstallShieldError id there.
    private external fun unpackInstaller(exePath: String, outDir: String, outcome: IntArray): Boolean
}
