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

set(PORT_SOURCES
    "${GTA2_PORT}/platform/crt_compat.cpp"
    "${GTA2_PORT}/platform/win32_shim.cpp"
    "${GTA2_PORT}/platform/dinput_android.cpp"
    "${GTA2_PORT}/platform/net_stub.cpp"
    "${GTA2_PORT}/render/exports.cpp"
    "${GTA2_PORT}/render/frame_android.cpp"
    "${GTA2_PORT}/render/gbh_android.cpp"
    "${GTA2_PORT}/render/vid_android.cpp"
    "${GTA2_PORT}/render/gl_renderer.cpp"
    "${GTA2_PORT}/dual-screen/dual_screen.cpp"
    "${GTA2_PORT}/audio/bink_android.cpp"
    "${GTA2_PORT}/audio/miles_android.cpp"
    "${GTA2_PORT}/audio/audio_android.cpp"
    "${GTA2_PORT}/android/jni_bridge.cpp"
    "${GTA2_PORT}/android/unshield_unpack.cpp"
)

option(GTA2_ENABLE_FANCY_LIGHTING "Enable fancy dynamic lighting and day/night cycle" ON)
if(GTA2_ENABLE_FANCY_LIGHTING)
    list(APPEND PORT_SOURCES
        "${GTA2_PORT}/lighting/day_night.cpp"
        "${GTA2_PORT}/lighting/dynamic_lights.cpp"
    )
    set(GTA2_FANCY_LIGHTING_DEF "-DGTA2_FANCY_LIGHTING=1")
else()
    set(GTA2_FANCY_LIGHTING_DEF "-DGTA2_FANCY_LIGHTING=0")
endif()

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
    -DGTA2_PORT=1
    -DGTA2_PORT_64BIT=1
    -DGTA2_PORT_ANDROID=1
    ${GTA2_FANCY_LIGHTING_DEF}
    "-I${GTA2_PORT}/lighting"
    -DNDEBUG
    -D_CRT_SECURE_NO_WARNINGS
    -fno-builtin-wcslen
    -O3
    -flto=thin
    -fomit-frame-pointer
    -ffunction-sections
    -fdata-sections
    -include "${GTA2_PORT}/compat/port_prefix.h"
)

target_link_options(gta2native PRIVATE
    -flto=thin
    -Wl,--gc-sections
    -Wl,--icf=safe
    -Wl,--as-needed
    -Wl,-O3
)

target_link_libraries(gta2native
    unshield
    z
    GLESv3
    EGL
    aaudio
    log
    android
)

set_source_files_properties(${CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(${PORT_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror")
set_source_files_properties("${GTA2_PORT}/render/exports.cpp" PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Werror;-Wno-cast-function-type-mismatch")
