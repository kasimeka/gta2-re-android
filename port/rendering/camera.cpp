// The game camera's port settings, read by its patches (02-opengl frame-interpolation-and-camera, 08-birds-eye-camera).
#include "rendering/view_settings.h"

namespace
{
CameraZoom gZoom = CameraZoom::Original();
bool gBirdsEye = false;
} // namespace

CameraZoom PortView::Zoom()
{
    return gZoom;
}

void PortView::SetZoom(CameraZoom zoom)
{
    gZoom = zoom;
}

bool PortView::BirdsEyeCamera()
{
    return gBirdsEye;
}

void PortView::SetBirdsEyeCamera(bool on)
{
    gBirdsEye = on;
}
