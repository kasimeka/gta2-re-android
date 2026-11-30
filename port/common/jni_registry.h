#pragma once
// Shared JNI plumbing. Every slice registers its natives on its own Kotlin class from JNI_OnLoad, so
// the library exports no Java_* symbols and a missing or mistyped native fails at load time.
#include <jni.h>

#include <cstddef>
#include <string>

namespace Jni
{
// Called once by JNI_OnLoad, before any slice registers.
void Init(JavaVM* vm);

JavaVM* Vm();

// Returns the JNIEnv of the calling thread, or nullptr if it is not attached.
JNIEnv* Env();

// Registers `count` natives on `className`; logs and returns false on failure.
bool RegisterNatives(JNIEnv* env, const char* className, const JNINativeMethod* methods, int count);

template <size_t N>
bool RegisterNatives(JNIEnv* env, const char* className, const JNINativeMethod (&methods)[N])
{
    return RegisterNatives(env, className, methods, static_cast<int>(N));
}

// JNINativeMethod holds every native as a void*: the one place a function pointer becomes one.
template <typename Fn>
constexpr auto Native(const char* name, const char* signature, Fn* function) -> JNINativeMethod
{
    return {.name = name, .signature = signature, .fnPtr = reinterpret_cast<void*>(function)}; // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
}

// Global reference to `className`, for slices that call back into Kotlin. Returns nullptr on failure.
jclass GlobalClass(JNIEnv* env, const char* className);

std::string ToString(JNIEnv* env, jstring value);
} // namespace Jni
