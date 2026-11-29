package com.gta2.android.gamedataimport

import com.gta2.android.common.NativeLibrary

/** InstallShield installer unpacking; bound by port/gamedataimport/gamedataimport_jni.cpp. */
internal object GameDataImportNative {
    init {
        NativeLibrary.load()
    }

    external fun unpackInstaller(exePath: String, outDir: String): Int
}
