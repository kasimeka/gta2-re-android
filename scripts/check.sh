#!/usr/bin/env bash
# Every local check, in the Nix dev shell; stops at the first failure.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

if [[ -z "${GTA2_CHECK_IN_DEV_SHELL:-}" ]]; then
  GTA2_CHECK_IN_DEV_SHELL=1 exec nix develop --command "${BASH_SOURCE[0]}" "$@"
fi

readonly allowed_licences=Apache-2.0,MIT,BSD-2-Clause,BSD-3-Clause,0BSD,ISC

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

# The compile_commands.json directory of the newest native build with every optional slice and the mods ON, or every
# one OFF, and no developer variant: picked by the switches CMake was configured with, since a build that needs no
# reconfigure keeps its old one.
db_with() {
  python3 -c '
import pathlib, re, sys
def plain(cache):
    text = cache.read_text()
    slices = re.findall(r"^GTA2_ENABLE_\w+:\w+=(\w+)$", text, re.M)
    variant = re.search(r"^GTA2_(ALLOC_CHECK|DEBUG_CHECKS|DEAD_CODE_MAP):\w+=ON$", text, re.M)
    return slices and all(v == sys.argv[1] for v in slices) and not variant
dirs = [p.parent for p in pathlib.Path("app/.cxx/RelWithDebInfo").glob("*/arm64-v8a/CMakeCache.txt")
        if plain(p) and (p.parent / "compile_commands.json").exists()]
print(max(dirs, key=lambda d: (d / "compile_commands.json").stat().st_mtime))' "$1"
}

# clang-tidy over the port sources that build (db_with ON or OFF) compiled.
tidy_build() {
  local db
  db=$(db_with "$1")
  python3 -c '
import json, os, sys
src = os.path.realpath("src") + os.sep
for entry in json.load(open(sys.argv[1] + "/compile_commands.json")):
    file = os.path.realpath(os.path.join(entry["directory"], entry["file"]))
    if file.startswith(src) and "/third_party/" not in file:
        print(file, end="\0")' "${db}" \
    | xargs -0 -P 8 -n 4 clang-tidy -p "${db}" --quiet
}

build() {
  local -r label=$1
  shift
  step "Release build and lint (${label})"
  gradle assembleRelease lintRelease "$@"
}

# The optional slices, from their one list (app/build.gradle.kts): each one's Gradle property, built off below, and its
# C++ switch, on for cppcheck.
step "Optional slices (app/build.gradle.kts)"
slices=$(gradle -q optionalSlices)
features=()
defines=()
while read -r property switch; do
  if [[ ! ${property} =~ ^[a-z][A-Za-z0-9]*$ || ! ${switch} =~ ^[A-Z][A-Z0-9_]*$ ]]; then
    printf 'Not an optional slice: %s %s\n' "${property}" "${switch}"
    exit 1
  fi
  features+=("${property}")
  defines+=("-DGTA2_${switch}")
done <<<"${slices}"
if ((${#features[@]} == 0)); then
  printf 'gradle optionalSlices listed none\n'
  exit 1
fi
readonly features defines

step "Patch series applies to build/src"
python3 scripts/patches.py check build/src patches

step "Formatting (clang-format, ktfmt, ruff, shfmt, nixfmt)"
git ls-files -z 'src/*.cpp' 'src/*.h' 'src/*.hpp' 'src/*.H' ':!src/third_party' \
  | xargs -0 clang-format --dry-run --Werror
git ls-files -z '*.kt' '*.kts' \
  | xargs -0 ktfmt --kotlinlang-style --enable-editorconfig --dry-run --set-exit-if-changed --quiet
ruff format --check
git ls-files -z '*.sh' | xargs -0 shfmt -d
nixfmt --check flake.nix

# Stands in for clang-tidy's readability-duplicate-include, which .clang-tidy turns off; its NOLINT still exempts
# a line.
step "Duplicate includes in src/"
# shellcheck disable=SC2016 # the $ fields are awk's, not the shell's
duplicates=$(
  git ls-files -z 'src/*.cpp' 'src/*.h' 'src/*.hpp' 'src/*.H' ':!src/third_party' \
    | xargs -0 awk '
      match($0, /^[ \t]*#[ \t]*include[ \t]*[<"][^>"]+[>"]/) && !/NOLINT\(readability-duplicate-include\)/ {
        name = substr($0, RSTART, RLENGTH)
        sub(/^[^<"]*/, "", name)
        if (seen[FILENAME, name]++) print FILENAME ":" FNR ": " $0
      }'
)
if [[ -n ${duplicates} ]]; then
  printf '%s\n' "${duplicates}"
  exit 1
fi

# Only src/android (and the vendored code) reaches Android: its headers, JNI, AAudio and Swappy.
step "Android code only in src/android"
stray=$(git grep --untracked -nE '^[ \t]*#[ \t]*include[ \t]*[<"](jni\.h|android/|aaudio/|swappy/)' -- 'src/*' \
  ':!src/android' ':!src/third_party' || true)
if [[ -n ${stray} ]]; then
  printf '%s\n' "${stray}"
  exit 1
fi

# A slice's sdk/ folder holds only the Windows SDK headers the game includes; their code lives in the slice itself.
step "Only headers in src/port/*/sdk"
code=$(git ls-files --cached --others --exclude-standard 'src/port/*/sdk/*' | grep -viE '\.(h|hpp)$' || true)
if [[ -n ${code} ]]; then
  printf '%s\n' "${code}"
  exit 1
fi

# The natives look Kotlin methods up by name; R8 drops any it sees nothing call, and JNI_OnLoad then fails on the
# phone. Each one needs a keep rule.
step "Kotlin methods the natives call are kept"
unkept=$(
  git grep --untracked -hoE 'GetStaticMethodID\([^,]+, "[A-Za-z_]+"' -- 'src/android/*' \
    | sed -E 's/.*"([A-Za-z_]+)"$/\1/' | sort -u \
    | while read -r method; do
      grep -qE "static [a-z]+ ${method}\(" app/proguard-rules.pro || printf '%s\n' "${method}"
    done
)
if [[ -n ${unkept} ]]; then
  printf 'No keep rule in app/proguard-rules.pro for: %s\n' "${unkept}"
  exit 1
fi

step "Python and shell (ruff, basedpyright, shellcheck)"
ruff check
basedpyright
git ls-files -z '*.sh' | xargs -0 shellcheck --enable=all

step "Kotlin (detekt, every rule)"
gradle detekt

# missingIncludeSystem and checkersReport are notes about cppcheck's own run, not findings. Upstream is analysed too,
# so unusedFunction sees its calls into the port, but only src/ is reported. port/win32/prefix.h is force-included as in the
# build: without it upstream headers such as mss.h stop the preprocessor and whole files go unanalysed.
step "C++ static analysis of src/ (cppcheck)"
# The native build's configure checks out its FetchContent libraries (build/_deps), whose headers src/ includes
gradle -q ':app:configureCMakeRelWithDebInfo[arm64-v8a]'
mkdir -p build/cppcheck
sdk_includes=()
for sdk in src/port/*/sdk; do
  sdk_includes+=("-I${sdk}")
done
cppcheck --enable=all --check-level=exhaustive --std=c++23 --language=c++ --error-exitcode=1 --inline-suppr --quiet \
  -j 8 --cppcheck-build-dir=build/cppcheck --suppress=missingIncludeSystem --suppress=checkersReport \
  '--suppress=*:build/src/*' '--suppress=*:build/_deps/*' '--suppress=*:src/third_party/*' --include=src/port/win32/prefix.h \
  -DGTA2_MODS "${defines[@]}" \
  -Isrc -Isrc/port -Isrc/features -Isrc/mods "${sdk_includes[@]}" -Isrc/mods/lighting \
  -Ibuild/src/Source -Ibuild/src -Ibuild/case-aliases -Ibuild/_deps/reg2_net-src/port/reg2net/common/include -Ibuild/_deps/reg2_net-src/port/reg2net/client/include \
  src build/src/Source

step "Unused dependencies (dependency-analysis)"
gradle --init-script scripts/dependency-analysis.init.gradle.kts buildHealth \
  || {
    cat build/reports/dependency-analysis/build-health-report.txt
    exit 1
  }

# Only what ships: the app's release runtime classpath, as resolved now, in the lockfile format osv-scanner reads.
step "Advisories and licences of shipped dependencies (osv-scanner)"
gradle -q :app:dependencies --configuration releaseRuntimeClasspath \
  | sed -nE 's/.*--- ([^: ]+:[^: ]+):([^ ]+)( -> ([^ ]+))?.*/\1:\2 \4/p' \
  | awk '{ split($1, c, ":"); v = ($2 != "") ? $2 : c[3]; print c[1] ":" c[2] ":" v "=releaseRuntimeClasspath" }' \
  | sort -u >"${work}/gradle.lockfile"
cat >"${work}/osv-scanner.toml" <<'EOF'
# deps.dev has no licence for this release; Material Components is Apache-2.0.
[[PackageOverrides]]
ecosystem = "Maven"
name = "com.google.android.material:material"
version = "1.14.0"
license.override = ["Apache-2.0"]
EOF
osv-scanner scan source --config "${work}/osv-scanner.toml" --licenses="${allowed_licences}" \
  --lockfile "${work}/gradle.lockfile"

for off in "${features[@]}"; do
  build "${off} off" "-Pgta2.${off}=false"
done
build "mods off (the vanilla game, without even the mods' stubs)" -Pgta2.mods=false
all_off=("${features[@]/#/-Pgta2.}")
build "all features off" "${all_off[@]/%/=false}" -Pgta2.mods=false
step "C++ lint of the compiled-out stubs (clang-tidy)"
tidy_build OFF

build "the phone's (every check on)" -Pgta2.allocCheck=true -Pgta2.debugChecks=true
# Last, so app/build holds the default (profiled) build.
build "default"
step "C++ lint of src/ (clang-tidy)"
tidy_build ON
# Built only in the allocation-check variant.
db=$(db_with ON)
clang-tidy -p "${db}" --quiet --extra-arg=-DGTA2_ALLOC_CHECK src/common/alloc_check.cpp

# A switch is defined when on and absent when off, and code tests it with #ifdef only: one defined to 0 would read as on.
step "No switch defined to 0"
# Only the builds configured since the build files last changed: an older one would be reconfigured before its next use.
newest_build_file=app/src/main/cpp/CMakeLists.txt
for build_file in app/build.gradle.kts src/*/sources.cmake src/*/*/sources.cmake; do
  if [[ ${build_file} -nt ${newest_build_file} ]]; then
    newest_build_file=${build_file}
  fi
done
zeroes=$(find app/.cxx -name compile_commands.json -newer "${newest_build_file}" -print0 \
  | xargs -0 -r grep -lE -e '-D ?GTA2_[A-Z0-9_]+=0\b' || true)
if [[ -n ${zeroes} ]]; then
  printf 'A GTA2_ switch is defined to 0 in:\n%s\n' "${zeroes}"
  exit 1
fi
value_tests=$(git grep -nE '^\+?[[:space:]]*#[[:space:]]*(el)?if[[:space:]]+[^d(]*\bGTA2_[A-Z0-9_]+' -- src patches ':!src/third_party' || true)
if [[ -n ${value_tests} ]]; then
  printf 'A GTA2_ switch tested for its value, not with #ifdef or defined():\n%s\n' "${value_tests}"
  exit 1
fi
