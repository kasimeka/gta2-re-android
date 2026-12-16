cmake_minimum_required(VERSION 3.22.1)
project(gta2native LANGUAGES C CXX)

set(GTA2_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../..")
set(GTA2_CORE "${GTA2_ROOT}/build/src")
set(GTA2_SRC "${GTA2_ROOT}/src")
set(GTA2_ALIASES "${GTA2_ROOT}/build/case-aliases")

# The upstream sources the game is built from (upstream/: these and the commit they are pinned to).
file(STRINGS "${GTA2_ROOT}/upstream/sources.txt" CORE_REL_SOURCES)
set(CORE_SOURCES "")
foreach(rel ${CORE_REL_SOURCES})
    if(NOT "${rel}" STREQUAL "")
        list(APPEND CORE_SOURCES "${GTA2_CORE}/${rel}")
    endif()
endforeach()

# Port sources: every slice's sources.cmake (src/port/<slice> for the vanilla game's, src/common, src/features/<slice>,
# src/mods/<slice>; the host's registration list is src/android), which appends its sources (relative to src/), any
# feature defines, include paths and link options, so adding a slice touches only its own folder and the registration
# list.
# An optional slice (app/build.gradle.kts lists them, in GTA2_OPTIONAL_SLICES, and sets each GTA2_ENABLE_<switch>):
# its ON sources and GTA2_<switch> defined when on, its OFF stubs and GTA2_<switch> undefined when off (code tests it
# only with #ifdef; scripts/check.sh refuses a switch defined to 0). A slice and its Android half each call it for their
# own sources.
function(gta2_optional_slice switch)
    cmake_parse_arguments(PARSE_ARGV 1 slice "" "" "ON;OFF")
    if(NOT switch IN_LIST GTA2_OPTIONAL_SLICES)
        message(FATAL_ERROR "${switch} is not an optional slice in app/build.gradle.kts")
    endif()
    if(GTA2_ENABLE_${switch})
        list(APPEND PORT_SOURCES ${slice_ON})
        list(APPEND PORT_DEFINES -DGTA2_${switch})
    else()
        list(APPEND PORT_SOURCES ${slice_OFF})
    endif()
    list(REMOVE_DUPLICATES PORT_DEFINES)
    set(PORT_SOURCES "${PORT_SOURCES}" PARENT_SCOPE)
    set(PORT_DEFINES "${PORT_DEFINES}" PARENT_SCOPE)
    set_property(GLOBAL APPEND PROPERTY GTA2_USED_SLICES "${switch}")
endfunction()

set(PORT_SOURCES "")
set(PORT_DEFINES "")
set(PORT_INCLUDES "")
set(PORT_LINK_OPTIONS "")
file(GLOB SLICE_SOURCE_LISTS CONFIGURE_DEPENDS "${GTA2_SRC}/port/*/sources.cmake" "${GTA2_SRC}/common/sources.cmake")
file(GLOB FEATURE_SOURCE_LISTS CONFIGURE_DEPENDS "${GTA2_SRC}/features/*/sources.cmake")
# GTA2_ENABLE_MODS=OFF (app/build.gradle.kts) builds the vanilla game: no mod's sources at all, not even a stub.
set(MOD_SOURCE_LISTS "")
if(GTA2_ENABLE_MODS)
    file(GLOB MOD_SOURCE_LISTS CONFIGURE_DEPENDS "${GTA2_SRC}/mods/*/sources.cmake")
    list(APPEND PORT_DEFINES -DGTA2_MODS)
endif()
# The optional features (src/features) and the mods (src/mods) after the vanilla game's slices; the Android host last,
# since its slices read the feature switches the others set.
foreach(slice_list ${SLICE_SOURCE_LISTS} ${FEATURE_SOURCE_LISTS} ${MOD_SOURCE_LISTS} "${GTA2_SRC}/android/sources.cmake")
    include("${slice_list}")
endforeach()

# Every slice Gradle lists has sources here; without mods, theirs are left out and their switches stay undefined.
get_property(GTA2_USED_SLICES GLOBAL PROPERTY GTA2_USED_SLICES)
foreach(switch ${GTA2_OPTIONAL_SLICES})
    if(NOT switch IN_LIST GTA2_USED_SLICES AND GTA2_ENABLE_MODS)
        message(FATAL_ERROR "No sources.cmake calls gta2_optional_slice(${switch}), which app/build.gradle.kts lists")
    endif()
endforeach()

list(TRANSFORM PORT_SOURCES PREPEND "${GTA2_SRC}/")

# Code generation shared by every target. Optimisation only in release builds; frame pointers always, so simpleperf
# and crash unwinding walk the stack through optimised code.
set(GTA2_OPTIMISED "$<CONFIG:Release,RelWithDebInfo>")
# Developer variant for scripts/strip_dead_code.py: unoptimised and without LTO, so every function in use gets its own
# section, and the link map records which sections --gc-sections kept.
option(GTA2_DEAD_CODE_MAP "Build unoptimised without LTO and write the link map" OFF)
if(GTA2_DEAD_CODE_MAP)
    set(GTA2_OPTIMISED "0")
endif()
add_library(gta2_codegen INTERFACE)
target_compile_options(gta2_codegen INTERFACE
    "$<${GTA2_OPTIMISED}:-O3;-flto=thin>"
    "$<$<BOOL:${GTA2_DEAD_CODE_MAP}>:-O0>"
    -fno-omit-frame-pointer
    -ffunction-sections
    -fdata-sections
    -fvisibility=hidden
    "$<$<COMPILE_LANGUAGE:CXX>:-fvisibility-inlines-hidden;-fno-exceptions;-fno-rtti>"
)

# Flags upstream and port must agree on, because both read the same structs and strings.
add_library(gta2_abi INTERFACE)
target_compile_options(gta2_abi INTERFACE
    -fshort-wchar # wchar_t is 2 bytes as on Win32: GXT text and upstream struct layouts depend on it
    -fsigned-char # char is signed as on x86 MSVC, which upstream's char arithmetic assumes
    -mms-bitfields # MSVC bit-field and struct layout, which upstream structs and save data assume
)

# Headers, feature switches and the forced prefix both halves compile against. Each slice that stands in for a Windows,
# DirectX or MSVC API keeps the headers the game includes for it in its sdk/ folder.
file(GLOB GTA2_SDK_DIRS LIST_DIRECTORIES true CONFIGURE_DEPENDS "${GTA2_SRC}/port/*/sdk")
add_library(gta2_game_headers INTERFACE)
target_include_directories(gta2_game_headers SYSTEM INTERFACE
    ${GTA2_SDK_DIRS}
    "${GTA2_CORE}/Source"
    "${GTA2_CORE}"
    "${GTA2_ALIASES}"
)
# Slices are included by their name ("rendering/rendering.h", "atlas/atlas.h", "radar/radar.h"), patches too.
target_include_directories(gta2_game_headers INTERFACE "${GTA2_SRC}" "${GTA2_SRC}/port" "${GTA2_SRC}/features")
if(GTA2_ENABLE_MODS)
    target_include_directories(gta2_game_headers INTERFACE "${GTA2_SRC}/mods")
endif()
# Developer variant, the phone's builds: every check on. Upstream's assert()s (NDEBUG undone, in the port's files too)
# and libc++'s debug hardening (bounds-checked containers, optional, span and iterators).
option(GTA2_DEBUG_CHECKS "Upstream's asserts and libc++'s debug hardening on" OFF)
if(GTA2_DEBUG_CHECKS)
    target_compile_options(gta2_game_headers INTERFACE -UNDEBUG -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG
                                                       -DGTA2_DEBUG_CHECKS)
endif()
target_compile_options(gta2_game_headers INTERFACE
    -fms-extensions # upstream headers use MSVC syntax (__int64, pointer-to-u32 casts)
    -fdeclspec # and __declspec attributes
    ${PORT_DEFINES}
    ${PORT_INCLUDES}
    -include "${GTA2_SRC}/port/win32/prefix.h"
)

set(UNSHIELD_DIR "${GTA2_SRC}/third_party/unshield")
set(UNSHIELD_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/unshield")

# unshield's own CMake generates this header; do the same for bionic, without iconv or dlfcn.
function(gta2_configure_unshield)
    set(PROJECT_NAME unshield)
    set(PROJECT_VERSION 1.6.2)
    foreach(h INTTYPES_H MEMORY_H STDBOOL_H STDINT_H STDLIB_H STRINGS_H STRING_H SYS_STAT_H SYS_TYPES_H UNISTD_H FNMATCH)
        set(HAVE_${h} 1)
    endforeach()
    set(SIZE_FORMAT "zi")
    set(USE_OUR_OWN_MD5 1)
    configure_file("${UNSHIELD_DIR}/lib/unshield_config.h.in" "${UNSHIELD_CONFIG_DIR}/lib/unshield_config.h")
endfunction()
gta2_configure_unshield()
add_library(unshield STATIC
    "${UNSHIELD_DIR}/lib/directory.c"
    "${UNSHIELD_DIR}/lib/file.c"
    "${UNSHIELD_DIR}/lib/file_group.c"
    "${UNSHIELD_DIR}/lib/helper.c"
    "${UNSHIELD_DIR}/lib/libunshield.c"
    "${UNSHIELD_DIR}/lib/log.c"
    "${UNSHIELD_DIR}/lib/md5/md5c.c"
)
target_include_directories(unshield PUBLIC
    "${UNSHIELD_CONFIG_DIR}"
    "${UNSHIELD_DIR}"
    "${UNSHIELD_DIR}/lib"
    "${UNSHIELD_DIR}/lib/md5"
)
target_compile_options(unshield PRIVATE
    -w
    -fshort-wchar # ThinLTO refuses to link modules whose wchar_t sizes differ
    -DHAVE_CONFIG_H
    -include "${UNSHIELD_CONFIG_DIR}/lib/unshield_config.h"
)
target_link_libraries(unshield PRIVATE gta2_codegen z)

# Upstream: MSVC-era code built as gnu++23 like the port (it compiles unchanged), with its legacy flags and warnings
# off. Its assert()s are off in release builds (CMake's NDEBUG), in the port's files too, which share its inline
# functions: the port's runtime checks are its own GTA2_ASSERTs. An object library, not an archive, so its bitcode joins
# the port's in one ThinLTO link.
add_library(gta2_core OBJECT ${CORE_SOURCES})
set_target_properties(gta2_core PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
target_link_libraries(gta2_core PRIVATE gta2_codegen gta2_abi gta2_game_headers)
target_compile_options(gta2_core PRIVATE
    -w
    -fno-strict-return # upstream non-void functions fall off their end; strict return would make that unreachable
    -Wno-c++11-narrowing # MSVC accepted narrowing brace initialisers; clang makes them errors, which -w leaves on
    -Wno-address-of-temporary # likewise for upstream taking the address of a temporary
    -Wno-dynamic-exception-spec # likewise for upstream throw() specifications, ill-formed since C++17
    -U_FORTIFY_SOURCE
    -D_FORTIFY_SOURCE=0 # upstream's MSVC-era string and memory calls were never run under fortify checks
    -D_CRT_SECURE_NO_WARNINGS
    -fno-builtin-wcslen # every wcslen must reach crt_compat's 2-byte version, never clang's builtin
)

# Port: strict C++23, warnings as errors; its runtime checks are GTA2_ASSERTs, on in every build.
add_library(gta2native SHARED
    ${PORT_SOURCES}
    $<TARGET_OBJECTS:gta2_core>
)
set_target_properties(gta2native PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_link_libraries(gta2native PRIVATE gta2_codegen gta2_abi gta2_game_headers)
target_compile_options(gta2native PRIVATE
    -Wall
    -Wextra
    -Wpedantic
    -Werror
    -Wconversion
    -Wsign-conversion
    -Wshadow
    -Wold-style-cast
    -Wcast-qual
    -Wnull-dereference
    -Wimplicit-fallthrough
    -Wundef
)

set(GTA2_EXPORTS "${CMAKE_CURRENT_LIST_DIR}/libgta2native.map")
# The ThinLTO link keeps each module's optimised code by its inputs' hash, so a link after a few changed sources
# optimises only those again; the output is the same.
set(GTA2_THINLTO_CACHE "-Wl,--thinlto-cache-dir=${CMAKE_BINARY_DIR}/thinlto-cache;-Wl,--thinlto-cache-policy=cache_size_bytes=1g")
target_link_options(gta2native PRIVATE
    "$<${GTA2_OPTIMISED}:-flto=thin;-Wl,--icf=safe;-Wl,-O3;${GTA2_THINLTO_CACHE}>"
    -Wl,--gc-sections
    -Wl,--as-needed
    -Wl,--exclude-libs,ALL
    "-Wl,--version-script=${GTA2_EXPORTS}"
    ${PORT_LINK_OPTIONS}
    "$<$<BOOL:${GTA2_DEAD_CODE_MAP}>:-Wl,-Map=${CMAKE_BINARY_DIR}/gta2native.map>"
)
set_target_properties(gta2native PROPERTIES LINK_DEPENDS "${GTA2_EXPORTS}")

# Swappy, the OpenGL half only (src/third_party/README.md). Its Java class comes from the app's class loader
# (app/build.gradle.kts), not a dex linked into the library.
set(SWAPPY_DIR "${GTA2_SRC}/third_party/swappy")
add_library(swappy_static STATIC
    "${SWAPPY_DIR}/games-frame-pacing/common/ChoreographerFilter.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/common/ChoreographerThread.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/common/CpuInfo.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/common/CPUTracer.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/common/Settings.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/common/SwappyCommon.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/common/SwappyDisplayManager.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/common/Thread.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/opengl/EGL.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/opengl/SwappyGL.cpp"
    "${SWAPPY_DIR}/games-frame-pacing/opengl/swappyGL_c.cpp"
    "${SWAPPY_DIR}/src/common/system_utils.cpp"
)
target_include_directories(swappy_static
    PUBLIC "${SWAPPY_DIR}/include"
    PRIVATE
        "${SWAPPY_DIR}/src/common"
        "${SWAPPY_DIR}/games-frame-pacing/common"
        "${SWAPPY_DIR}/games-frame-pacing/opengl"
)
target_compile_features(swappy_static PRIVATE cxx_std_17)
target_compile_options(swappy_static PRIVATE
    -w
    -fshort-wchar # ThinLTO refuses to link modules whose wchar_t sizes differ
)
target_compile_definitions(swappy_static PRIVATE ANDROIDGAMESDK_NO_BINARY_DEX_LINKAGE)
target_link_libraries(swappy_static PRIVATE gta2_codegen)

if(GTA2_ENABLE_REG2_MULTIPLAYER)
    include(FetchContent)
    # One checkout for every build directory (scripts/check.sh's cppcheck reads its headers there)
    set(FETCHCONTENT_BASE_DIR "${GTA2_ROOT}/build/_deps")
    if(EXISTS "${GTA2_ROOT}/build/reg2-net")
        set(FETCHCONTENT_SOURCE_DIR_REG2_NET "${GTA2_ROOT}/build/reg2-net")
    endif()
    # reG2's network client package (port/reg2net/client), which brings in its common package itself
    FetchContent_Declare(
        reg2_net
        GIT_REPOSITORY https://github.com/kasimeka/reG2.git
        GIT_TAG db94116fe7de0b9421c179cf72c19716edbc0983
        SOURCE_SUBDIR port/reg2net/client
    )
    FetchContent_MakeAvailable(reg2_net)
    foreach(target reg2client reg2net_common)
        # Match gta2_core's ABI (2-byte wchar_t, signed char, MSVC bitfields) so ThinLTO links cleanly.
        target_link_libraries(${target} PRIVATE gta2_abi)
        # Its data files open where the game's do
        target_compile_options(${target} PRIVATE -include "${GTA2_SRC}/mods/reg2-multiplayer/reg2client_files.h")
    endforeach()
    target_include_directories(gta2native SYSTEM PRIVATE "${reg2_net_SOURCE_DIR}/port/reg2net/common/include"
        "${reg2_net_SOURCE_DIR}/port/reg2net/client/include")
endif()

target_link_libraries(gta2native PRIVATE
    $<$<BOOL:${GTA2_ENABLE_REG2_MULTIPLAYER}>:reg2client>
    swappy_static
    unshield
    z
    GLESv3
    EGL
    aaudio
    log
    android
)
