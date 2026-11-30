#include "common/jni_registry.h"

#include <android/log.h>

#include "common/gta2_assert.h"

namespace
{
JavaVM* gVm = nullptr;
}

namespace Jni
{
void Init(JavaVM* vm)
{
    GTA2_ASSERT(vm != nullptr, "JNI_OnLoad passed no JavaVM");
    gVm = vm;
}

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
