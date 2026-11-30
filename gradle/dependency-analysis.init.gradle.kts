// Unused-dependency check (scripts/check.sh): `gradle --init-script gradle/dependency-analysis.init.gradle.kts
// buildHealth`.
// Applied from outside the build so the app never depends on it; its artifacts are still in verification-metadata.xml.
beforeProject {
    if (this == rootProject) {
        buildscript.repositories.gradlePluginPortal()
        buildscript.dependencies.add("classpath", "com.autonomousapps:dependency-analysis-gradle-plugin:3.21.0")
        // The build script locks its plugin classpath after this runs; the check's plugin is not in that lock.
        buildscript.configurations.getByName("classpath").withDependencies {
            buildscript.configurations.getByName("classpath").resolutionStrategy.deactivateDependencyLocking()
        }
    }
}

afterProject {
    pluginManager.apply("com.autonomousapps.dependency-analysis")
    if (this == rootProject) {
        extensions.getByName("dependencyAnalysis").withGroovyBuilder {
            "issues" { "all" { "onUnusedDependencies" { "severity"("fail") } } }
        }
    }
}
