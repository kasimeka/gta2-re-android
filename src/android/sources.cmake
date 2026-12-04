# The Android host: JNI_OnLoad (the registration list), the JNI registry and log backend, then each slice's natives
# from its own sources.cmake (android/port/<slice>, android/features/<slice>, android/mods/<slice>). Included after
# every portable slice, so their feature switches are set.
list(APPEND PORT_SOURCES android/jni_onload.cpp android/common/jni_registry.cpp android/common/log.cpp)
file(GLOB ANDROID_SLICE_LISTS CONFIGURE_DEPENDS "${GTA2_SRC}/android/port/*/sources.cmake"
     "${GTA2_SRC}/android/features/*/sources.cmake")
if(GTA2_ENABLE_MODS)
    file(GLOB ANDROID_MOD_LISTS CONFIGURE_DEPENDS "${GTA2_SRC}/android/mods/*/sources.cmake")
    list(APPEND ANDROID_SLICE_LISTS ${ANDROID_MOD_LISTS})
endif()
foreach(android_slice_list ${ANDROID_SLICE_LISTS})
    include("${android_slice_list}")
endforeach()
