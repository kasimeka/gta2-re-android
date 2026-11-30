// Camera and the reference view width.
#include "common/jni_registry.h"

#include <array>
#include "rendering/rendering.h"
#include "rendering/view.h"
#include "rendering/view_settings.h"
#include <jni.h>

namespace
{
void SetViewWidth(JNIEnv* /*unused*/, jobject /*unused*/, jint width)
{
    PortView::SetWidth(width);
}

void SetCameraZoom(JNIEnv* /*unused*/, jobject /*unused*/, jfloat zoom)
{
    PortView::SetZoom(CameraZoom::Nearest(zoom));
}
} // namespace

namespace PortRendering
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("setViewWidth", "(I)V", SetViewWidth),
        Jni::Native("setCameraZoom", "(F)V", SetCameraZoom),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/rendering/RenderingNative", kMethods);
}
} // namespace PortRendering
