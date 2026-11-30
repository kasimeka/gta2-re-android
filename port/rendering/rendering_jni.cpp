// Camera and the reference view width.
#include "common/jni_registry.h"
#include "rendering/rendering.h"
#include "rendering/view_settings.h"

namespace
{
jint SetViewWidth(JNIEnv*, jobject, jint width)
{
    return PortView::SetWidth(width).Pixels();
}

void SetCameraZoom(JNIEnv*, jobject, jfloat zoom)
{
    PortView::SetZoom(CameraZoom::Nearest(zoom));
}
} // namespace

namespace PortRendering
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"setViewWidth", "(I)I", reinterpret_cast<void*>(SetViewWidth)},
        {"setCameraZoom", "(F)V", reinterpret_cast<void*>(SetCameraZoom)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/rendering/RenderingNative", kMethods);
}
} // namespace PortRendering
