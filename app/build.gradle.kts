import java.util.Properties

plugins {
    id("com.android.application")
}

// Optional features; e.g. `gradle assembleRelease -Pgta2.dualScreen=false` compiles dual-screen out.
fun feature(name: String, default: Boolean = true) =
    (findProperty("gta2.$name") as String?)?.toBooleanStrict() ?: default
val fancyLighting = feature("fancyLighting")
val dualScreen = feature("dualScreen")
val wideSpawn = feature("wideSpawn")
val birdsEyeCamera = feature("birdsEyeCamera")
val sound3d = feature("sound3d")
// Developer variant, off by default: `-Pgta2.allocCheck=true` counts heap allocations (README, "Asserts and the allocation check").
val allocCheck = feature("allocCheck", default = false)
fun onOff(on: Boolean) = if (on) "ON" else "OFF"

val localProps = Properties().apply {
    val f = rootProject.file("local.properties")
    if (f.exists()) f.inputStream().use { load(it) }
}

android {
    namespace = "com.gta2.android"
    compileSdk = 37
    buildToolsVersion = "36.0.0"
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "com.gta2.android"
        minSdk = 28
        targetSdk = 37
        versionCode = 1
        versionName = "1.0.0"

        ndk {
            abiFilters += listOf("arm64-v8a")
        }

        buildConfigField("boolean", "FANCY_LIGHTING", fancyLighting.toString())
        buildConfigField("boolean", "DUAL_SCREEN", dualScreen.toString())
        buildConfigField("boolean", "BIRDS_EYE_CAMERA", birdsEyeCamera.toString())
        buildConfigField("boolean", "SOUND_3D", sound3d.toString())

        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DANDROID_STL=c++_shared",
                    "-DGTA2_ALLOC_CHECK=${onOff(allocCheck)}",
                    "-DGTA2_ENABLE_FANCY_LIGHTING=${onOff(fancyLighting)}",
                    "-DGTA2_ENABLE_DUAL_SCREEN=${onOff(dualScreen)}",
                    "-DGTA2_ENABLE_WIDE_SPAWN=${onOff(wideSpawn)}",
                    "-DGTA2_ENABLE_BIRDS_EYE_CAMERA=${onOff(birdsEyeCamera)}",
                    "-DGTA2_ENABLE_SOUND_3D=${onOff(sound3d)}"
                )
            }
        }
    }

    buildFeatures {
        buildConfig = true
        // Native libraries from AARs (games-frame-pacing's Swappy) for CMake's find_package.
        prefab = true
    }

    signingConfigs {
        val storePath = localProps.getProperty("release.storeFile")
        if (!storePath.isNullOrBlank()) {
            create("release") {
                storeFile = file(storePath)
                storePassword = localProps.getProperty("release.storePassword", "")
                keyAlias = localProps.getProperty("release.keyAlias", "")
                keyPassword = localProps.getProperty("release.keyPassword", "")
            }
        }
    }

    packaging {
        dex {
            useLegacyPackaging = false
        }
        jniLibs {
            useLegacyPackaging = false
        }
        resources {
            excludes += "kotlin-tooling-metadata.json"
            excludes += "META-INF/*.version"
            excludes += "DebugProbesKt.bin"
            excludes += "META-INF/androidx/*/*/LICENSE.txt"
        }
    }

    buildTypes {
        debug {
            signingConfig = signingConfigs.findByName("release")
        }
        release {
            signingConfig = signingConfigs.findByName("release")
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlin {
        compilerOptions {
            jvmDefault.set(org.jetbrains.kotlin.gradle.dsl.JvmDefaultMode.NO_COMPATIBILITY)
            freeCompilerArgs.addAll(
                "-Xsam-conversions=indy",
                "-Xassertions=jvm"
            )
        }
    }

    lint {
        warningsAsErrors = true
        abortOnError = true
        checkAllWarnings = true
        checkReleaseBuilds = true
        explainIssues = true
        disable += setOf("ChromeOsAbiSupport", "ConvertToWebp", "IconLauncherShape")
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.19.1")
    implementation("androidx.appcompat:appcompat:1.8.0")
    implementation("com.google.android.material:material:1.14.0")
    implementation("org.tukaani:xz:1.12")
    // Installs src/main/baseline-prof.txt at first launch, so the app's Kotlin runs compiled from the start.
    implementation("androidx.profileinstaller:profileinstaller:1.4.1")
    // Swappy: frames paced to the display, each with its presentation time (port/game/game_thread.cpp).
    implementation("androidx.games:games-frame-pacing:2.1.3")
    debugImplementation("com.squareup.leakcanary:leakcanary-android:2.14")
}
