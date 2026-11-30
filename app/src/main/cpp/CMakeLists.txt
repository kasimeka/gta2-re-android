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

# Patch-only feature (08-birds-eye-camera); its runtime switch is a port setting, off by default.
option(GTA2_ENABLE_BIRDS_EYE_CAMERA "Option to keep the camera zoomed out while driving" ON)
if(GTA2_ENABLE_BIRDS_EYE_CAMERA)
    list(APPEND PORT_DEFINES -DGTA2_BIRDS_EYE_CAMERA=1)
else()
    list(APPEND PORT_DEFINES -DGTA2_BIRDS_EYE_CAMERA=0)
endif()

list(TRANSFORM PORT_SOURCES PREPEND "${GTA2_PORT}/")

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
    -O3
    -flto=thin
    -fshort-wchar
    -fomit-frame-pointer
    -ffunction-sections
    -fdata-sections
    -fvisibility=hidden
    -w
    -DHAVE_CONFIG_H
    -include "${UNSHIELD_CONFIG_DIR}/lib/unshield_config.h"
)
target_link_libraries(unshield z)

add_library(gta2native SHARED ${CORE_SOURCES} ${PORT_SOURCES})

target_include_directories(gta2native SYSTEM PRIVATE
    "${GTA2_PORT}/compat"
    "${GTA2_CORE}/Source"
    "${GTA2_CORE}"
    "${GTA2_ALIASES}"
)
target_include_directories(gta2native PRIVATE
    "${GTA2_PORT}"
)

target_compile_options(gta2native PRIVATE
    -std=gnu++17
    -fsigned-char
    -U_FORTIFY_SOURCE
    -D_FORTIFY_SOURCE=0
    -fshort-wchar
    -mms-bitfields
    -fno-strict-return
    -fms-extensions
    -fdeclspec
    -Wno-c++11-narrowing
    -Wno-address-of-temporary
    -Wno-dynamic-exception-spec
    ${PORT_DEFINES}
    ${PORT_INCLUDES}
    -DNDEBUG
    -D_CRT_SECURE_NO_WARNINGS
    -fno-builtin-wcslen
    -O3
    -flto=thin
    -fomit-frame-pointer
    -ffunction-sections
    -fdata-sections
    -fvisibility=hidden
    -fvisibility-inlines-hidden
    -fno-exceptions
    -fno-rtti
    -include "${GTA2_PORT}/compat/port_prefix.h"
)

set(GTA2_EXPORTS "${CMAKE_CURRENT_LIST_DIR}/libgta2native.map")
target_link_options(gta2native PRIVATE
    -flto=thin
    -Wl,--gc-sections
    -Wl,--icf=safe
    -Wl,--as-needed
    -Wl,-O3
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

target_link_libraries(gta2native
    swappy_static
    unshield
    z
    GLESv3
    EGL
    aaudio
    log
    android
)

# Upstream sources keep the target's gnu++17 with warnings off and NDEBUG (their asserts stay off: untested against
# what the original game relies on); the port's own code is strict C++23 with assert() on.
set(PORT_STRICT "-std=c++23;-Wall;-Wextra;-Wpedantic;-Werror;-UNDEBUG")
set_source_files_properties(${CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(${PORT_SOURCES} PROPERTIES COMPILE_OPTIONS "${PORT_STRICT}")
