// The camera height Kotlin selects, read by the 08-birds-eye-camera patch.
#include "birdseyecamera/birds_eye_camera.h"

namespace
{
PortBirdsEyeCamera::CameraHeight gHeight = PortBirdsEyeCamera::CameraHeight::Rising;
} // namespace

auto PortBirdsEyeCamera::Height() -> CameraHeight
{
    return gHeight;
}

void PortBirdsEyeCamera::SetHeight(CameraHeight height)
{
    gHeight = height;
}
