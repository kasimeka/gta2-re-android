list(APPEND PORT_SOURCES common/crt_compat.cpp common/win32_shim.cpp common/net_stub.cpp common/jni_registry.cpp common/gta2_assert.cpp common/gl_program.cpp)

# Developer variant, not a feature: counts each thread's heap allocations and asserts there are none on the game
# thread in steady play and in the audio callback (common/alloc_check.h).
option(GTA2_ALLOC_CHECK "Count heap allocations per thread and assert none on hot paths" OFF)
if(GTA2_ALLOC_CHECK)
    list(APPEND PORT_SOURCES common/alloc_check.cpp)
    list(APPEND PORT_DEFINES -DGTA2_ALLOC_CHECK=1)
    list(APPEND PORT_LINK_OPTIONS
        "-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=posix_memalign,--wrap=aligned_alloc,--wrap=memalign")
else()
    list(APPEND PORT_DEFINES -DGTA2_ALLOC_CHECK=0)
endif()
