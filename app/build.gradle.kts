import java.util.Properties

plugins {
    id("com.android.application")
}

// Optional features; e.g. `gradle assembleRelease -Pgta2.dualScreen=false` compiles dual-screen out.
fun feature(name: String, default: Boolean = true) =
    (findProperty("gta2.$name") as String?)?.toBooleanStrict() ?: default

/**
 * An optional slice: `-Pgta2.<property>=false` compiles it out. Its [switch] names its BuildConfig flag and CMake's
 * GTA2_ENABLE_<switch> (gta2_optional_slice in its sources.cmake); [kotlin] is its Kotlin source set under src/, built
 * instead of the stub beside it (<kotlin>_off), when it has one.
 */
class OptionalSlice(val property: String, val switch: String, val kotlin: String? = null) {
    val on = feature(property)
}

// The one list of optional slices; scripts/check.sh reads it through the optionalSlices task.
val optionalSlices =
    listOf(
        OptionalSlice("fancyLighting", "FANCY_LIGHTING", "mods/lighting"),
        OptionalSlice("dualScreen", "DUAL_SCREEN", "dualscreen"),
        OptionalSlice("spawnDistance", "SPAWN_DISTANCE", "mods/spawndistance"),
        OptionalSlice("birdsEyeCamera", "BIRDS_EYE_CAMERA", "mods/birdseyecamera"),
        OptionalSlice("churchArrow", "CHURCH_ARROW", "mods/churcharrow"),
        OptionalSlice("radar", "RADAR", "mods/radar"),
        OptionalSlice("sound3d", "SOUND_3D", "sound3d"),
        OptionalSlice("textureAtlas", "TEXTURE_ATLAS"),
    )
// Developer variant, off by default: `-Pgta2.allocCheck=true` counts heap allocations (README, "Profiling").
val allocCheck = feature("allocCheck", default = false)
// Developer variant, off by default: `-Pgta2.deadCodeMap=true` builds for scripts/strip_dead_code.py.
val deadCodeMap = feature("deadCodeMap", default = false)

fun onOff(on: Boolean) = if (on) "ON" else "OFF"

// Each optional slice's property and switch, one per line, for scripts/check.sh.
tasks.register("optionalSlices") {
    group = "help"
    description = "Lists the optional slices: each one's Gradle property and C++ switch"
    val lines = optionalSlices.map { "${it.property} ${it.switch}" }
    doLast { lines.forEach(::println) }
}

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
        versionCode = 5
        versionName = "1.4.0"

        ndk {
            // The native library is arm64-only on purpose; x86 ChromeOS is not a target.
            //noinspection ChromeOsAbiSupport
            abiFilters += abis
        }

        optionalSlices.forEach { buildConfigField("boolean", it.switch, it.on.toString()) }

        externalNativeBuild {
            cmake {
                arguments +=
                    listOf(
                        "-DANDROID_STL=c++_static",
                        "-DGTA2_ALLOC_CHECK=${onOff(allocCheck)}",
                        "-DGTA2_DEAD_CODE_MAP=${onOff(deadCodeMap)}",
                        "-DGTA2_OPTIONAL_SLICES=${optionalSlices.joinToString(";") { it.switch }}",
                    ) + optionalSlices.map { "-DGTA2_ENABLE_${it.switch}=${onOff(it.on)}" }
            }
        }
    }

    buildFeatures {
        buildConfig = true
    }

    // Each optional slice's Kotlin, or its stub (src/<slice>_off) when the slice is compiled out.
    sourceSets.getByName("main") {
        optionalSlices.forEach { slice ->
            slice.kotlin?.let { kotlin.directories.add(if (slice.on) "src/$it/java" else "src/${it}_off/java") }
        }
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
