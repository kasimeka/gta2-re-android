// The view and camera settings Kotlin sets (rendering_jni.cpp); read through view.h.
#pragma once
#include <stdint.h>

#include "rendering/view.h"

namespace PortView
{
// The valid width nearest the requested one becomes the view's (vid.cpp); returns it.
RefWidth SetWidth(int32_t requested);
// camera.cpp
void SetZoom(CameraZoom zoom);
void SetBirdsEyeCamera(bool on);
} // namespace PortView
