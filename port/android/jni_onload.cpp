// The host: the library's only exported symbol. Lists every slice that owns natives and hands common's Win32 shim the
// renderer's exports; adding a slice with natives means adding one line here.
#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "common/port_api.h"
#include "rendering/rendering.h"
#include <algorithm>
#include <array>
#include <jni.h>

extern "C" JNIEXPORT auto JNI_OnLoad(JavaVM* javaVm, void* /*unused*/) -> jint
{
    Jni::Init(javaVm);
    Win32Shim::SetExportLookup(PortRendering::FindExport);
    JNIEnv* env = Jni::Env();
    if (env == nullptr)
    {
        return JNI_ERR;
    }
    using Registrar = bool (*)(JNIEnv*);
    constexpr auto kSlices = std::to_array<Registrar>({
        PortGame::RegisterNatives,
        PortRendering::RegisterNatives,
        PortBirdsEyeCamera::RegisterNatives,
        PortChurchArrow::RegisterNatives,
        PortRadar::RegisterNatives,
        PortRadarMap::RegisterNatives,
        PortSpawnDistance::RegisterNatives,
        PortInterp::RegisterNatives,
        PortHud::RegisterNatives,
        PortDualScreen::RegisterNatives,
        PortLighting::RegisterNatives,
        PortSound::RegisterNatives,
        PortSound3d::RegisterNatives,
        PortControls::RegisterNatives,
        PortGameDataImport::RegisterNatives,
        PortSettings::RegisterNatives,
    });
    const bool registered = std::ranges::all_of(kSlices, [env](Registrar registerSlice) { return registerSlice(env); });
    return registered ? JNI_VERSION_1_6 : JNI_ERR;
}
