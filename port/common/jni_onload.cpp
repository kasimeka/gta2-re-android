// The library's only exported symbol. Lists every slice that owns natives, the way a host lists its
// modules; adding a slice with natives means adding one line here.
#include "common/jni_registry.h"

#include <android/log.h>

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

namespace
{
JavaVM* gVm = nullptr;
}

namespace Jni
{
JavaVM* Vm()
{
    return gVm;
}

JNIEnv* Env()
{
    JNIEnv* env = nullptr;
    if (!gVm || gVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK)
    {
        return nullptr;
    }
    return env;
}

bool RegisterNatives(JNIEnv* env, const char* className, const JNINativeMethod* methods, int count)
{
    jclass cls = env->FindClass(className);
    if (!cls)
    {
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_ERROR, "GTA2_JNI", "class not found: %s", className);
        return false;
    }
    const bool ok = env->RegisterNatives(cls, methods, count) == JNI_OK;
    if (!ok)
    {
        env->ExceptionClear();
        __android_log_print(ANDROID_LOG_ERROR, "GTA2_JNI", "RegisterNatives failed for %s", className);
    }
    env->DeleteLocalRef(cls);
    return ok;
}

jclass GlobalClass(JNIEnv* env, const char* className)
{
    jclass local = env->FindClass(className);
    if (!local)
    {
        env->ExceptionClear();
        return nullptr;
    }
    jclass global = static_cast<jclass>(env->NewGlobalRef(local));
    env->DeleteLocalRef(local);
    return global;
}

std::string ToString(JNIEnv* env, jstring value)
{
    const char* chars = value ? env->GetStringUTFChars(value, nullptr) : nullptr;
    std::string out = chars ? chars : "";
    if (chars)
    {
        env->ReleaseStringUTFChars(value, chars);
    }
    return out;
}
} // namespace Jni

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*)
{
    gVm = vm;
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
