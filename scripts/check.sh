#!/usr/bin/env bash
# Every local check, in the Nix dev shell; stops at the first failure.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

if [[ -z "${GTA2_CHECK_IN_DEV_SHELL:-}" ]]; then
  GTA2_CHECK_IN_DEV_SHELL=1 exec nix develop --command "${BASH_SOURCE[0]}" "$@"
fi

readonly features=(fancyLighting dualScreen wideSpawn birdsEyeCamera sound3d)
readonly allowed_licences=Apache-2.0,MIT,BSD-2-Clause,BSD-3-Clause,0BSD,ISC
readonly dependency_analysis=com.autonomousapps:dependency-analysis-gradle-plugin:3.21.0

work=$(mktemp -d)
readonly work
current="setup"

finish() {
  local -r status=$?
  rm -rf "${work}"
  if ((status == 0)); then
    printf '\nAll checks passed.\n'
  else
    printf '\nFAILED (exit %d): %s\n' "${status}" "${current}" >&2
  fi
}
trap finish EXIT

step() {
  current=$1
  printf '\n==> %s\n' "${current}"
}

tool() {
  nix shell --inputs-from . "nixpkgs#$1" --command "$@"
}

build() {
  local -r label=$1
  shift
  step "Release build and lint (${label})"
  gradle assembleRelease lintRelease "$@"
}

step "Patch series applies to build/src"
python3 scripts/patches.py check build/src patches

step "Kotlin dead code (detekt Unused* rules)"
cat >"${work}/detekt.yml" <<'EOF'
comments: {active: false}
complexity: {active: false}
coroutines: {active: false}
empty-blocks: {active: false}
exceptions: {active: false}
naming: {active: false}
performance: {active: false}
potential-bugs: {active: false}
style:
  active: true
  UnusedImports: {active: true}
  UnusedParameter: {active: true}
  UnusedPrivateClass: {active: true}
  UnusedPrivateMember: {active: true}
  UnusedPrivateProperty: {active: true}
EOF
detekt --input app/src --excludes '**/*_off/**' --config "${work}/detekt.yml"

# Report only: unusedFunction also lists functions called through namespaces or registered as pointers. Upstream
# and vendored code are not ours to prune.
step "C++ dead code report for port/ (cppcheck unusedFunction)"
mkdir -p build/cppcheck
cppcheck --enable=unusedFunction --cppcheck-build-dir=build/cppcheck -j 8 --std=c++17 --language=c++ --quiet \
  '--suppress=unusedFunction:build/src/*' '--suppress=unusedFunction:port/third_party/*' \
  -DGTA2_FANCY_LIGHTING=1 -DGTA2_DUAL_SCREEN=1 -DGTA2_WIDE_SPAWN=1 -DGTA2_BIRDS_EYE_CAMERA=1 -DGTA2_ALLOC_CHECK=0 \
  -Iport -Iport/compat -Iport/lighting -Ibuild/src/Source -Ibuild/src -Ibuild/case-aliases \
  port build/src/Source

step "Unused dependencies (dependency-analysis)"
cat >"${work}/dependency-analysis.init.gradle.kts" <<'EOF'
beforeProject {
    if (this == rootProject) {
        buildscript.repositories.gradlePluginPortal()
        buildscript.dependencies.add("classpath", System.getenv("GTA2_DEPENDENCY_ANALYSIS"))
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
EOF
GTA2_DEPENDENCY_ANALYSIS=${dependency_analysis} \
  gradle --init-script "${work}/dependency-analysis.init.gradle.kts" buildHealth ||
  {
    cat build/reports/dependency-analysis/build-health-report.txt
    exit 1
  }

# Only what ships: the app's runtime classpath and Swappy, which is linked into the native library.
step "Advisories and licences of shipped dependencies (osv-scanner)"
cat >"${work}/lock.init.gradle.kts" <<'EOF'
allprojects {
    dependencyLocking { lockFile.set(file(System.getenv("GTA2_AUDIT_DIR") + "/gradle.lockfile")) }
    configurations.matching { it.name in setOf("releaseRuntimeClasspath", "swappy") }.configureEach {
        resolutionStrategy.activateDependencyLocking()
    }
}
EOF
GTA2_AUDIT_DIR=${work} gradle --quiet --init-script "${work}/lock.init.gradle.kts" :app:dependencies --write-locks >/dev/null
cat >"${work}/osv-scanner.toml" <<'EOF'
# deps.dev has no licence for this release; Material Components is Apache-2.0.
[[PackageOverrides]]
ecosystem = "Maven"
name = "com.google.android.material:material"
version = "1.14.0"
license.override = ["Apache-2.0"]
EOF
tool osv-scanner scan source --config "${work}/osv-scanner.toml" --licenses="${allowed_licences}" \
  --lockfile "${work}/gradle.lockfile"

for off in "${features[@]}"; do
  build "${off} off" "-Pgta2.${off}=false"
done
all_off=("${features[@]/#/-Pgta2.}")
build "all features off" "${all_off[@]/%/=false}"

# Last, so app/build holds the default (profiled) build.
build "default"
