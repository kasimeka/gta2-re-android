// Camera, frame interpolation and the reference view width.
#include "common/jni_registry.h"

extern "C" int gta2_port_set_view_width(int width);
extern "C" void gta2_port_set_camera_zoom(float zoom);
extern "C" void gta2_port_set_interpolation(int on);
extern "C" void gta2_port_set_birds_eye_camera(int on);

namespace
{
jint SetViewWidth(JNIEnv*, jobject, jint width)
{
    return gta2_port_set_view_width(width);
}

void SetCameraZoom(JNIEnv*, jobject, jfloat zoom)
{
    gta2_port_set_camera_zoom(zoom);
}

void SetInterpolation(JNIEnv*, jobject, jboolean on)
{
    gta2_port_set_interpolation(on ? 1 : 0);
}

void SetBirdsEyeCamera(JNIEnv*, jobject, jboolean on)
{
    gta2_port_set_birds_eye_camera(on ? 1 : 0);
}
} // namespace

namespace PortRendering
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setViewWidth", "(I)I", reinterpret_cast<void*>(SetViewWidth)},
        {"setCameraZoom", "(F)V", reinterpret_cast<void*>(SetCameraZoom)},
        {"setInterpolation", "(Z)V", reinterpret_cast<void*>(SetInterpolation)},
        {"setBirdsEyeCamera", "(Z)V", reinterpret_cast<void*>(SetBirdsEyeCamera)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/rendering/RenderingNative", kMethods);
}
} // namespace PortRendering
