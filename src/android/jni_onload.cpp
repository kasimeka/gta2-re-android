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
        PortInterp::RegisterNatives,
        PortHud::RegisterNatives,
        PortDualScreen::RegisterNatives,
        PortSound::RegisterNatives,
        PortSound3d::RegisterNatives,
        PortControls::RegisterNatives,
        PortGameDataImport::RegisterNatives,
        PortSettings::RegisterNatives,
    });
#ifdef GTA2_MODS
    constexpr auto kMods = std::to_array<Registrar>({
        PortLighting::RegisterNatives,
        PortTimeOfDay::RegisterNatives,
        PortRadar::RegisterNatives,
        PortRadarMap::RegisterNatives,
        PortChurchArrow::RegisterNatives,
        PortBirdsEyeCamera::RegisterNatives,
        PortSpawnDistance::RegisterNatives,
        PortReg2Multiplayer::RegisterNatives,
    });
#else
    // The vanilla game (GTA2_ENABLE_MODS=OFF) has none of the mods' code.
    constexpr std::array<Registrar, 0> kMods{};
#endif
    const auto registers = [env](Registrar registerSlice) { return registerSlice(env); };
    const bool registered = std::ranges::all_of(kSlices, registers) && std::ranges::all_of(kMods, registers);
    return registered ? JNI_VERSION_1_6 : JNI_ERR;
}
