#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "common/gta2_assert.h"
#include "mods/reg2-multiplayer/adapter.h"
#include "mods/reg2-multiplayer/overlay.h"
#include "mods/reg2-multiplayer/reg2_bridge.h"

#include <array>
#include <jni.h>
#include <string>
#include <vector>

namespace
{

JavaVM* g_vm = nullptr;
jclass g_bridge_class = nullptr;
jmethodID g_on_native_state = nullptr;

std::string to_std_string(JNIEnv* env, jstring s)
{
    if (!s)
    {
        return "";
    }
    const char* chars = env->GetStringUTFChars(s, nullptr);
    std::string out(chars ? chars : "");
    if (chars)
    {
        env->ReleaseStringUTFChars(s, chars);
    }
    return out;
}

void ensure_bridge(JNIEnv* env)
{
    if (g_vm == nullptr)
    {
        env->GetJavaVM(&g_vm);
    }
    if (g_bridge_class == nullptr)
    {
        jclass local = env->FindClass("com/gta2/android/mods/reg2multiplayer/Reg2MultiplayerBridge");
        if (local != nullptr)
        {
            g_bridge_class = reinterpret_cast<jclass>(env->NewGlobalRef(local));
            g_on_native_state =
                env->GetStaticMethodID(g_bridge_class, "onNativeState", "(IILjava/lang/String;Z[Ljava/lang/String;)V");
            env->DeleteLocalRef(local);
        }
    }
}

void emit_jni_state(PortReg2Multiplayer::SessionEventKind kind, int port, const std::string& host, bool is_host,
                    const std::vector<std::string>& peers)
{
    if (g_vm == nullptr || g_bridge_class == nullptr || g_on_native_state == nullptr)
    {
        return;
    }
    JNIEnv* env = nullptr;
    bool attached = false;
    const jint rc = g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (rc == JNI_EDETACHED)
    {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK || env == nullptr)
        {
            return;
        }
        attached = true;
    }
    else if (rc != JNI_OK || env == nullptr)
    {
        return;
    }

    jstring jhost = env->NewStringUTF(host.c_str());
    jclass str_cls = env->FindClass("java/lang/String");
    jobjectArray jpeers = env->NewObjectArray(static_cast<jsize>(peers.size()), str_cls, nullptr);
    for (size_t i = 0; i < peers.size(); ++i)
    {
        jstring s = env->NewStringUTF(peers[i].c_str());
        env->SetObjectArrayElement(jpeers, static_cast<jsize>(i), s);
        env->DeleteLocalRef(s);
    }
    env->CallStaticVoidMethod(g_bridge_class, g_on_native_state, static_cast<jint>(kind), static_cast<jint>(port),
                              jhost, is_host ? JNI_TRUE : JNI_FALSE, jpeers);
    env->DeleteLocalRef(jpeers);
    env->DeleteLocalRef(str_cls);
    env->DeleteLocalRef(jhost);
    if (attached)
    {
        g_vm->DetachCurrentThread();
    }
}

void Host(JNIEnv* env, jobject /*unused*/, jint port, jstring player_name)
{
    ensure_bridge(env);
    PortReg2Multiplayer::SetSessionEventCallback(emit_jni_state);
    PortReg2Multiplayer::StartHostSession(port, to_std_string(env, player_name));
}

void Join(JNIEnv* env, jobject /*unused*/, jstring host, jint port, jstring player_name)
{
    ensure_bridge(env);
    PortReg2Multiplayer::SetSessionEventCallback(emit_jni_state);
    PortReg2Multiplayer::StartJoinSession(to_std_string(env, host), port, to_std_string(env, player_name));
}

void Leave(JNIEnv* env, jobject /*unused*/)
{
    ensure_bridge(env);
    PortReg2Multiplayer::SetSessionEventCallback(emit_jni_state);
    PortReg2Multiplayer::StopSession();
}

// A reG2 server starts its own matches: the lobby's button does nothing here
void StartMatch(JNIEnv* /*unused*/, jobject /*unused*/)
{
}

void OverlayOpen(JNIEnv* /*unused*/, jobject /*unused*/, jboolean open)
{
    PortReg2Multiplayer::SetOverlayOpen(open == JNI_TRUE);
}

// Before the chat presses a key (Reg2ChatTyper): the character its press types, for the server's copy of the line
void TypedByKey(JNIEnv* /*unused*/, jobject /*unused*/, jint dik, jint ch)
{
    GTA2_ASSERT(dik > 0 && dik <= 0xFF, "scan code %d is not a DIK code", dik);
    GTA2_ASSERT(ch >= 0 && ch <= 0xFFFF, "character %d is not UTF-16", ch);
    PortReg2Multiplayer::NoteTyped(static_cast<uint8_t>(dik), static_cast<uint16_t>(ch));
}

// The chat lines showing now, one a line (UI thread; the game thread publishes them each frame)
auto ChatText(JNIEnv* env, jobject /*unused*/) -> jstring
{
    static std::string text;
    PortReg2Multiplayer::ChatLines(text);
    return env->NewStringUTF(text.c_str());
}

} // namespace

namespace PortReg2Multiplayer
{

auto RegisterNatives(JNIEnv* env) -> bool
{
    static const auto kMethods = std::to_array({
        Jni::Native("nativeHost", "(ILjava/lang/String;)V", Host),
        Jni::Native("nativeJoin", "(Ljava/lang/String;ILjava/lang/String;)V", Join),
        Jni::Native("nativeLeave", "()V", Leave),
        Jni::Native("nativeStartMatch", "()V", StartMatch),
        Jni::Native("nativeSetOverlayOpen", "(Z)V", OverlayOpen),
    });
    static const auto kChatMethods = std::to_array({
        Jni::Native("noteTyped", "(II)V", TypedByKey),
        Jni::Native("chatText", "()Ljava/lang/String;", ChatText),
    });
    return Jni::RegisterNatives(env, "com/gta2/android/mods/reg2multiplayer/Reg2MultiplayerBridge", kMethods) &&
           Jni::RegisterNatives(env, "com/gta2/android/mods/reg2multiplayer/Reg2ChatNative", kChatMethods);
}

} // namespace PortReg2Multiplayer
