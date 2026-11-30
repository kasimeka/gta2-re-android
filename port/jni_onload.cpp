// The host: the library's only exported symbol. Lists every slice that owns natives and wires the slices' capabilities
// together (common's Win32 shim to the renderer's exports, the touch controls over the renderer's frames, dual-screen's
// frame layout, sound3d's placement into the mixer); adding a slice with natives means adding one line here.
#include "common/jni_registry.h"
#include "common/port_api.h"
#include "controls/controls.h"
#include "dualscreen/dual_screen.h"
#include "game/game.h"
#include "gamedataimport/gamedataimport.h"
#include "hud/hud.h"
#include "interpolation/interpolation.h"
#include "lighting/lighting.hpp"
#include "rendering/rendering.h"
#include "settings/settings.h"
#include "sound/sound.h"
#include "sound3d/sound3d.h"

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*)
{
    Jni::Init(vm);
    Win32Shim::SetExportLookup(PortRendering::FindExport);
    PortRendering::SetOverlay(PortControls::Overlay());
    PortRendering::SetFramePlanner(PortDualScreen::Planner());
    PortAudio::SetPlacer(PortSound3d::Placer());
    JNIEnv* env = Jni::Env();
    if (!env)
    {
        return JNI_ERR;
    }
    using Registrar = bool (*)(JNIEnv*);
    constexpr Registrar kSlices[] = {
        PortGame::RegisterNatives,
        PortRendering::RegisterNatives,
        PortInterp::RegisterNatives,
        PortHud::RegisterNatives,
        PortDualScreen::RegisterNatives,
        PortLighting::RegisterNatives,
        PortSound::RegisterNatives,
        PortSound3d::RegisterNatives,
        PortControls::RegisterNatives,
        PortGameDataImport::RegisterNatives,
        PortSettings::RegisterNatives,
    };
    for (Registrar registerSlice : kSlices)
    {
        if (!registerSlice(env))
        {
            return JNI_ERR;
        }
    }
    return JNI_VERSION_1_6;
}
