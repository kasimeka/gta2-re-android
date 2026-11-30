#include "common/jni_registry.h"

#include <android/log.h>
#include <jni.h>
#include <string>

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

auto Vm() -> JavaVM*
{
    return gVm;
}

auto Env() -> JNIEnv*
{
    JNIEnv* env = nullptr;
    if ((gVm == nullptr) || gVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK)
    {
        return nullptr;
    }
    return env;
}

auto RegisterNatives(JNIEnv* env, const char* className, const JNINativeMethod* methods, int count) -> bool
{
    jclass cls = env->FindClass(className);
    if (cls == nullptr)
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

auto GlobalClass(JNIEnv* env, const char* className) -> jclass
{
    jclass local = env->FindClass(className);
    if (local == nullptr)
    {
        env->ExceptionClear();
        return nullptr;
    }
    auto global = static_cast<jclass>(env->NewGlobalRef(local));
    env->DeleteLocalRef(local);
    return global;
}

auto ToString(JNIEnv* env, jstring value) -> std::string
{
    const char* chars = (value != nullptr) ? env->GetStringUTFChars(value, nullptr) : nullptr;
    std::string out = (chars != nullptr) ? chars : "";
    if (chars != nullptr)
    {
        env->ReleaseStringUTFChars(value, chars);
    }
    return out;
}
} // namespace Jni
