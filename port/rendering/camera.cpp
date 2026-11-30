// The game camera's zoom, read by the 02-opengl frame-interpolation-and-camera patch.
#include "rendering/view.h"
#include "rendering/view_settings.h"

namespace
{
CameraZoom gZoom = CameraZoom::Original();
} // namespace

auto PortView::Zoom() -> CameraZoom
{
    return gZoom;
}

void PortView::SetZoom(CameraZoom zoom)
{
    gZoom = zoom;
}
