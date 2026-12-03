# The Android host: JNI_OnLoad (the registration list), the JNI registry and log backend, then each slice's natives
# from its own android/<slice>/sources.cmake. Included after every portable slice, so their feature switches are set.
list(APPEND PORT_SOURCES android/jni_onload.cpp android/common/jni_registry.cpp android/common/log.cpp)
file(GLOB ANDROID_SLICE_LISTS CONFIGURE_DEPENDS "${GTA2_PORT}/android/*/sources.cmake" "${GTA2_PORT}/android/mods/*/sources.cmake")
foreach(android_slice_list ${ANDROID_SLICE_LISTS})
    include("${android_slice_list}")
endforeach()
