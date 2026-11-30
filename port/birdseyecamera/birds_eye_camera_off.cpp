// Built instead of the bird's-eye camera slice when GTA2_ENABLE_BIRDS_EYE_CAMERA=OFF: the patch leaves its hooks out,
// so the camera always rises with driving speed.
#include "birdseyecamera/birds_eye_camera.h"
#include <jni.h>

// Kotlin builds its bird's-eye camera stub without natives: nothing to bind.
auto PortBirdsEyeCamera::RegisterNatives(JNIEnv* /*unused*/) -> bool
{
    return true;
}
