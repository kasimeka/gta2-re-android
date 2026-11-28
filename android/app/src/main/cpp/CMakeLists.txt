cmake_minimum_required(VERSION 3.22.1)
project(gta2native LANGUAGES CXX)

set(GTA2_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../..")
set(GTA2_CORE "${GTA2_ROOT}")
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
    "${GTA2_PORT}/audio/bink_android.cpp"
    "${GTA2_PORT}/audio/miles_android.cpp"
    "${GTA2_PORT}/audio/audio_android.cpp"
    "${GTA2_PORT}/android/jni_bridge.cpp"
)

add_library(gta2native SHARED ${CORE_SOURCES} ${PORT_SOURCES})

target_include_directories(gta2native PRIVATE
    "${GTA2_PORT}/compat"
    "${GTA2_CORE}/Source"
    "${GTA2_CORE}"
    "${GTA2_ALIASES}"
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
    -w
    -Wno-c++11-narrowing
    -Wno-address-of-temporary
    -Wno-dynamic-exception-spec
    -DGTA2_PORT=1
    -DGTA2_PORT_64BIT=1
    -DGTA2_PORT_ANDROID=1
    -DNDEBUG
    -D_CRT_SECURE_NO_WARNINGS
    -fno-builtin-wcslen
    -O3
    -ffunction-sections
    -fdata-sections
    -include "${GTA2_PORT}/compat/port_prefix.h"
)

target_link_options(gta2native PRIVATE
    -Wl,--gc-sections
    -Wl,--as-needed
)

target_link_libraries(gta2native
    GLESv3
    EGL
    aaudio
    log
    android
)
