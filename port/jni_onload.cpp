// The host: the library's only exported symbol. Lists every slice that owns natives and wires common's Win32 shim to
// the renderer; adding a slice with natives means adding one line here.
#include "common/jni_registry.h"
#include "common/port_api.h"
#include "rendering/exports.h"

namespace PortGame { bool RegisterNatives(JNIEnv* env); }
namespace PortRendering { bool RegisterNatives(JNIEnv* env); }
namespace PortHud { bool RegisterNatives(JNIEnv* env); }
namespace PortDualScreen { bool RegisterNatives(JNIEnv* env); }
namespace PortLighting { bool RegisterNatives(JNIEnv* env); }
namespace PortSound { bool RegisterNatives(JNIEnv* env); }
namespace PortSound3d { bool RegisterNatives(JNIEnv* env); }
namespace PortControls { bool RegisterNatives(JNIEnv* env); }
namespace PortGameDataImport { bool RegisterNatives(JNIEnv* env); }
namespace PortSettings { bool RegisterNatives(JNIEnv* env); }

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*)
{
    Jni::Init(vm);
    Win32Shim::SetExportLookup(PortRendering::FindExport);
    JNIEnv* env = Jni::Env();
    if (!env)
    {
        return JNI_ERR;
    }
    using Registrar = bool (*)(JNIEnv*);
    constexpr Registrar kSlices[] = {
        PortGame::RegisterNatives,
        PortRendering::RegisterNatives,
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
