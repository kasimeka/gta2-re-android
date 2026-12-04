#include "android/common/jni_registry.h"

#include <android/log.h>
#include <jni.h>
#include <span>
#include <string>

#include "common/gta2_assert.h"

namespace
{
JavaVM* gVm = nullptr;
}

namespace Jni
{
void Init(JavaVM* javaVm)
{
    GTA2_ASSERT(javaVm != nullptr, "JNI_OnLoad passed no JavaVM");
    gVm = javaVm;
}

auto Vm() -> JavaVM*
{
    return gVm;
}

auto Env() -> JNIEnv*
{
    JNIEnv* env = nullptr;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): GetEnv takes void**
    if ((gVm == nullptr) || gVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK)
    {
        return nullptr;
    }
    return env;
}

auto RegisterNatives(JNIEnv* env, const char* className, std::span<const JNINativeMethod> methods) -> bool
{
    jclass cls = env->FindClass(className);
    if (cls == nullptr)
    {
        env->ExceptionClear();
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): Android's C logging API
        __android_log_print(ANDROID_LOG_ERROR, "GTA2_JNI", "class not found: %s", className);
        return false;
    }
    const bool registered = env->RegisterNatives(cls, methods.data(), static_cast<jint>(methods.size())) == JNI_OK;
    if (!registered)
    {
        env->ExceptionClear();
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): Android's C logging API
        __android_log_print(ANDROID_LOG_ERROR, "GTA2_JNI", "RegisterNatives failed for %s", className);
    }
    env->DeleteLocalRef(cls);
    return registered;
}

auto GlobalClass(JNIEnv* env, const char* className) -> jclass
{
    jclass local = env->FindClass(className);
    if (local == nullptr)
    {
        env->ExceptionClear();
        return nullptr;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast): NewGlobalRef returns the jclass it was given
    auto* global = static_cast<jclass>(env->NewGlobalRef(local));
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
