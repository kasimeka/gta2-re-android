cmake_minimum_required(VERSION 3.22.1)
project(gta2native LANGUAGES C CXX)

set(GTA2_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../..")
set(GTA2_CORE "${GTA2_ROOT}/build/src")
set(GTA2_PORT "${GTA2_ROOT}/port")
set(GTA2_ALIASES "${GTA2_ROOT}/build/case-aliases")

file(STRINGS "${GTA2_PORT}/sources.txt" CORE_REL_SOURCES)
set(CORE_SOURCES "")
foreach(rel ${CORE_REL_SOURCES})
    if(NOT "${rel}" STREQUAL "")
        list(APPEND CORE_SOURCES "${GTA2_CORE}/${rel}")
    endif()
endforeach()

# Port sources: the host's registration list (jni_onload.cpp) plus every slice's port/<slice>/sources.cmake, which
# appends its sources (relative to port/), any feature defines, include paths and link options, so adding a slice
# touches only its own folder and the registration list.
set(PORT_SOURCES jni_onload.cpp)
set(PORT_DEFINES "")
set(PORT_INCLUDES "")
set(PORT_LINK_OPTIONS "")
file(GLOB SLICE_SOURCE_LISTS CONFIGURE_DEPENDS "${GTA2_PORT}/*/sources.cmake")
foreach(slice_list ${SLICE_SOURCE_LISTS})
    include("${slice_list}")
endforeach()

# Patch-only feature (06-spawn-distance): no port sources, just the switch its #if reads.
option(GTA2_ENABLE_WIDE_SPAWN "Cars and peds spawn and despawn well off screen" ON)
if(GTA2_ENABLE_WIDE_SPAWN)
    list(APPEND PORT_DEFINES -DGTA2_WIDE_SPAWN=1)
else()
    list(APPEND PORT_DEFINES -DGTA2_WIDE_SPAWN=0)
endif()

list(TRANSFORM PORT_SOURCES PREPEND "${GTA2_PORT}/")

# Code generation shared by every target. Optimisation only in release builds; frame pointers always, so simpleperf
# and crash unwinding walk the stack through optimised code.
set(GTA2_OPTIMISED "$<CONFIG:Release,RelWithDebInfo>")
add_library(gta2_codegen INTERFACE)
target_compile_options(gta2_codegen INTERFACE
    "$<${GTA2_OPTIMISED}:-O3;-flto=thin>"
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

# Headers, feature switches and the forced prefix both halves compile against.
add_library(gta2_game_headers INTERFACE)
target_include_directories(gta2_game_headers SYSTEM INTERFACE
    "${GTA2_PORT}/compat"
    "${GTA2_CORE}/Source"
    "${GTA2_CORE}"
    "${GTA2_ALIASES}"
)
target_include_directories(gta2_game_headers INTERFACE "${GTA2_PORT}")
target_compile_options(gta2_game_headers INTERFACE
    -fms-extensions # upstream headers use MSVC syntax (__int64, pointer-to-u32 casts)
    -fdeclspec # and __declspec attributes
    ${PORT_DEFINES}
    ${PORT_INCLUDES}
    -include "${GTA2_PORT}/compat/port_prefix.h"
)

set(UNSHIELD_DIR "${GTA2_PORT}/third_party/unshield")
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
file(GLOB UNSHIELD_SOURCES
    "${UNSHIELD_DIR}/lib/*.c"
    "${UNSHIELD_DIR}/lib/md5/md5c.c"
)
add_library(unshield STATIC ${UNSHIELD_SOURCES})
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

# Upstream: MSVC-era C++17 with its legacy flags, warnings off and NDEBUG (its asserts stay off: untested against what
# the original game relies on). An object library, not an archive, so its bitcode joins the port's in one ThinLTO link.
add_library(gta2_core OBJECT ${CORE_SOURCES})
set_target_properties(gta2_core PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON)
target_link_libraries(gta2_core PRIVATE gta2_codegen gta2_abi gta2_game_headers)
target_compile_options(gta2_core PRIVATE
    -w
    -fno-strict-return # upstream non-void functions fall off their end; strict return would make that unreachable
    -Wno-c++11-narrowing # MSVC accepted narrowing brace initialisers; clang makes them errors, which -w leaves on
    -Wno-address-of-temporary # likewise for upstream taking the address of a temporary
    -Wno-dynamic-exception-spec # likewise for upstream throw() specifications, ill-formed in C++17
    -U_FORTIFY_SOURCE
    -D_FORTIFY_SOURCE=0 # upstream's MSVC-era string and memory calls were never run under fortify checks
    -DNDEBUG
    -D_CRT_SECURE_NO_WARNINGS
    -fno-builtin-wcslen # every wcslen must reach crt_compat's 2-byte version, never clang's builtin
)

# Port: strict C++23, warnings as errors, assert() on.
add_library(gta2native SHARED ${PORT_SOURCES} $<TARGET_OBJECTS:gta2_core>)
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
    -UNDEBUG
)

set(GTA2_EXPORTS "${CMAKE_CURRENT_LIST_DIR}/libgta2native.map")
target_link_options(gta2native PRIVATE
    "$<${GTA2_OPTIMISED}:-flto=thin;-Wl,--icf=safe;-Wl,-O3>"
    -Wl,--gc-sections
    -Wl,--as-needed
    -Wl,--exclude-libs,ALL
    "-Wl,--version-script=${GTA2_EXPORTS}"
    ${PORT_LINK_OPTIONS}
)
set_target_properties(gta2native PROPERTIES LINK_DEPENDS "${GTA2_EXPORTS}")

# Swappy's static library, unpacked from its AAR into GTA2_SWAPPY_DIR by app/build.gradle.kts.
set(GTA2_SWAPPY_LIB "${GTA2_SWAPPY_DIR}/libs/android.${ANDROID_ABI}/libswappy_static.a")
if(NOT EXISTS "${GTA2_SWAPPY_LIB}")
    message(FATAL_ERROR "${GTA2_SWAPPY_LIB} is missing: run gradle's unpackSwappy task first")
endif()
add_library(swappy_static STATIC IMPORTED)
set_target_properties(swappy_static PROPERTIES
    IMPORTED_LOCATION "${GTA2_SWAPPY_LIB}"
    INTERFACE_INCLUDE_DIRECTORIES "${GTA2_SWAPPY_DIR}/include"
)

target_link_libraries(gta2native PRIVATE
    swappy_static
    unshield
    z
    GLESv3
    EGL
    aaudio
    log
    android
)
