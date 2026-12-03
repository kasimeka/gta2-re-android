import java.util.Properties

plugins {
    id("com.android.application")
}

// Optional features; e.g. `gradle assembleRelease -Pgta2.dualScreen=false` compiles dual-screen out.
fun feature(name: String, default: Boolean = true) =
    (findProperty("gta2.$name") as String?)?.toBooleanStrict() ?: default

val fancyLighting = feature("fancyLighting")
val dualScreen = feature("dualScreen")
val spawnDistance = feature("spawnDistance")
val birdsEyeCamera = feature("birdsEyeCamera")
val churchArrow = feature("churchArrow")
val radar = feature("radar")
val sound3d = feature("sound3d")
val textureAtlas = feature("textureAtlas")
// Developer variant, off by default: `-Pgta2.allocCheck=true` counts heap allocations (README, "Profiling").
val allocCheck = feature("allocCheck", default = false)
// Developer variant, off by default: `-Pgta2.deadCodeMap=true` builds for scripts/strip_dead_code.py.
val deadCodeMap = feature("deadCodeMap", default = false)

fun onOff(on: Boolean) = if (on) "ON" else "OFF"

val abis = listOf("arm64-v8a")

// detekt (the dev shell's, configured by detekt.yml) over every Kotlin source, feature stubs and build scripts
// included; any finding fails `check` and `lintRelease`.
val detektSources =
    listOf(
        "app/src",
        "app/build.gradle.kts",
        "build.gradle.kts",
        "settings.gradle.kts",
        "scripts/dependency-analysis.init.gradle.kts",
    )
val detekt =
    tasks.register<Exec>("detekt") {
        group = "verification"
        val report = layout.buildDirectory.file("reports/detekt.txt")
        inputs.files(detektSources.map { rootProject.file(it) }, rootProject.file("detekt.yml"))
        outputs.file(report)
        workingDir = rootDir
        commandLine(
            "detekt",
            "--all-rules",
            "--build-upon-default-config",
            "--config",
            "detekt.yml",
            "--input",
            detektSources.joinToString(","),
            "--report",
            "txt:${report.get().asFile}",
        )
    }

tasks.configureEach {
    if (name == "check" || name == "lintRelease") {
        dependsOn(detekt)
    }
}

val localProps =
    Properties().apply {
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
        versionCode = 4
        versionName = "1.3.0"

        ndk {
            // The native library is arm64-only on purpose; x86 ChromeOS is not a target.
            //noinspection ChromeOsAbiSupport
            abiFilters += abis
        }

        buildConfigField("boolean", "FANCY_LIGHTING", fancyLighting.toString())
        buildConfigField("boolean", "DUAL_SCREEN", dualScreen.toString())
        buildConfigField("boolean", "BIRDS_EYE_CAMERA", birdsEyeCamera.toString())
        buildConfigField("boolean", "CHURCH_ARROW", churchArrow.toString())
        buildConfigField("boolean", "RADAR", radar.toString())
        buildConfigField("boolean", "SPAWN_DISTANCE", spawnDistance.toString())
        buildConfigField("boolean", "SOUND_3D", sound3d.toString())

        externalNativeBuild {
            cmake {
                arguments +=
                    listOf(
                        "-DANDROID_STL=c++_static",
                        "-DGTA2_ALLOC_CHECK=${onOff(allocCheck)}",
                        "-DGTA2_DEAD_CODE_MAP=${onOff(deadCodeMap)}",
                        "-DGTA2_ENABLE_FANCY_LIGHTING=${onOff(fancyLighting)}",
                        "-DGTA2_ENABLE_DUAL_SCREEN=${onOff(dualScreen)}",
                        "-DGTA2_ENABLE_SPAWN_DISTANCE=${onOff(spawnDistance)}",
                        "-DGTA2_ENABLE_BIRDS_EYE_CAMERA=${onOff(birdsEyeCamera)}",
                        "-DGTA2_ENABLE_CHURCH_ARROW=${onOff(churchArrow)}",
                        "-DGTA2_ENABLE_RADAR=${onOff(radar)}",
                        "-DGTA2_ENABLE_SOUND_3D=${onOff(sound3d)}",
                        "-DGTA2_ENABLE_TEXTURE_ATLAS=${onOff(textureAtlas)}",
                    )
            }
        }
    }

    buildFeatures {
        buildConfig = true
    }

    // Each optional feature's Kotlin slice, or its stub (src/<slice>_off) when the feature is compiled out.
    sourceSets.getByName("main") {
        mapOf(
                "mods/lighting" to fancyLighting,
                "dualscreen" to dualScreen,
                "mods/birdseyecamera" to birdsEyeCamera,
                "mods/churcharrow" to churchArrow,
                "mods/radar" to radar,
                "mods/spawndistance" to spawnDistance,
                "sound3d" to sound3d,
            )
            .forEach { (slice, on) -> kotlin.directories.add(if (on) "src/$slice/java" else "src/${slice}_off/java") }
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
            ndk {
                // Full native symbols go into app bundles for Play's crash and ANR stacks.
                debugSymbolLevel = "FULL"
            }
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
        }
    }

    kotlin {
        // Java and Kotlin bytecode both follow the toolchain; the dev shell's JDK 21 satisfies it.
        jvmToolchain(21)
        compilerOptions {
            allWarningsAsErrors.set(true)
            progressiveMode.set(true)
            jvmDefault.set(org.jetbrains.kotlin.gradle.dsl.JvmDefaultMode.NO_COMPATIBILITY)
            freeCompilerArgs.addAll(
                "-Xsam-conversions=indy",
                "-Xassertions=jvm",
            )
        }
    }

    lint {
        warningsAsErrors = true
        abortOnError = true
        checkAllWarnings = true
        checkReleaseBuilds = true
        explainIssues = true
        // Per-file exceptions for files that cannot carry a suppression comment.
        lintConfig = file("lint.xml")
        disable +=
            setOf(
                "AndroidGradlePluginVersion", // versions pinned to the phone's dev setup
                "GradleDependency", // versions pinned to the phone's dev setup
                "NewerVersionAvailable", // versions pinned to the phone's dev setup
            )
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

// Every artifact Gradle fetches is pinned by its checksum in gradle/verification-metadata.xml, so a changed version
// (transitive ones too) fails the build until it is refreshed:
//   gradle --write-verification-metadata sha256 assembleRelease assembleDebug lintRelease
//   gradle --write-verification-metadata sha256 --init-script scripts/dependency-analysis.init.gradle.kts buildHealth
dependencies {
    implementation("androidx.core:core:1.19.1")
    constraints {
        // Material and appcompat ask for core-ktx 1.2.0, whose extensions now live in core: compile against the
        // empty 1.19.1 that the app ships, not old copies of them.
        implementation("androidx.core:core-ktx:1.19.1")
    }
    implementation("androidx.appcompat:appcompat:1.8.0")
    implementation("com.google.android.material:material:1.14.0")
    implementation("org.tukaani:xz:1.12")
    // Installs src/main/baseline-prof.txt at first launch, so the app's Kotlin runs compiled from the start.
    runtimeOnly("androidx.profileinstaller:profileinstaller:1.4.1")
    debugRuntimeOnly("com.squareup.leakcanary:leakcanary-android:2.14")
}
