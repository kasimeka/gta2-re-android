// Loads the Android plugin at the root as well, so the check's dependency-analysis plugin (scripts/) can see it; its
// version is in settings.gradle.kts.
plugins {
    id("com.android.application") apply false
}
