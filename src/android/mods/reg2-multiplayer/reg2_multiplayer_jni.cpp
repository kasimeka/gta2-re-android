#include "android/common/jni_registry.h"
#include "android/natives.h"
#include "common/gta2_assert.h"
#include "mods/reg2-multiplayer/adapter.h"
#include "mods/reg2-multiplayer/overlay.h"
#include "mods/reg2-multiplayer/reg2_bridge.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <jni.h>
#include <string>
#include <vector>

namespace
{
constexpr const char* kBridgeClass = "com/gta2/android/mods/reg2multiplayer/Reg2MultiplayerBridge";
jclass gBridgeClass = nullptr;
jmethodID gOnNativeState = nullptr;

// The session's changes to Kotlin (Reg2MultiplayerBridge.onNativeState), from the UI or the game thread
void EmitState(PortReg2Multiplayer::SessionEventKind kind, int port, const std::string& host, bool isHost,
               const std::vector<std::string>& peers)
{
    JNIEnv* env = Jni::Env();
    if (env == nullptr || gOnNativeState == nullptr)
    {
        return;
    }
    jstring jHost = env->NewStringUTF(host.c_str());
    jclass stringClass = env->FindClass("java/lang/String");
    jobjectArray jPeers = env->NewObjectArray(static_cast<jsize>(peers.size()), stringClass, nullptr);
    for (size_t i = 0; i < peers.size(); ++i)
    {
        jstring peer = env->NewStringUTF(peers[i].c_str());
        env->SetObjectArrayElement(jPeers, static_cast<jsize>(i), peer);
        env->DeleteLocalRef(peer);
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): JNI
    env->CallStaticVoidMethod(gBridgeClass, gOnNativeState, static_cast<jint>(kind), static_cast<jint>(port), jHost,
                              isHost ? JNI_TRUE : JNI_FALSE, jPeers);
    env->DeleteLocalRef(jPeers);
    env->DeleteLocalRef(stringClass);
    env->DeleteLocalRef(jHost);
}

void Host(JNIEnv* env, jobject /*unused*/, jint port, jstring playerName)
{
    PortReg2Multiplayer::StartHostSession(port, Jni::ToString(env, playerName));
}

void Join(JNIEnv* env, jobject /*unused*/, jstring host, jint port, jstring playerName)
{
    PortReg2Multiplayer::StartJoinSession(Jni::ToString(env, host), port, Jni::ToString(env, playerName));
}

void Leave(JNIEnv* /*unused*/, jobject /*unused*/)
{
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
void TypedByKey(JNIEnv* /*unused*/, jobject /*unused*/, jint dik, jint typed)
{
    GTA2_ASSERT(dik > 0 && dik <= 0xFF, "scan code %d is not a DIK code", dik);
    GTA2_ASSERT(typed >= 0 && typed <= 0xFFFF, "character %d is not UTF-16", typed);
    PortReg2Multiplayer::NoteTyped(static_cast<uint8_t>(dik), static_cast<uint16_t>(typed));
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
    if (!Jni::RegisterNatives(env, kBridgeClass, kMethods) ||
        !Jni::RegisterNatives(env, "com/gta2/android/mods/reg2multiplayer/Reg2ChatNative", kChatMethods))
    {
        return false;
    }
    gBridgeClass = Jni::GlobalClass(env, kBridgeClass);
    gOnNativeState = gBridgeClass != nullptr ? env->GetStaticMethodID(gBridgeClass, "onNativeState",
                                                                      "(IILjava/lang/String;Z[Ljava/lang/String;)V")
                                             : nullptr;
    SetSessionEventCallback(EmitState);
    return gOnNativeState != nullptr;
}

} // namespace PortReg2Multiplayer
