#include <jni.h>

#include "mods/reg2-multiplayer/reg2_bridge.h"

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

void emit_jni_state(PortMultiplayer::SessionEventKind kind, int port, const std::string& host, bool is_host,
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

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeHost(JNIEnv* env,
                                                                                           jobject /* thiz */,
                                                                                           jint port,
                                                                                           jstring player_name)
{
    ensure_bridge(env);
    PortMultiplayer::SetSessionEventCallback(emit_jni_state);
    PortMultiplayer::StartHostSession(port, to_std_string(env, player_name));
}

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeJoin(JNIEnv* env,
                                                                                           jobject /* thiz */,
                                                                                           jstring host, jint port,
                                                                                           jstring player_name)
{
    ensure_bridge(env);
    PortMultiplayer::SetSessionEventCallback(emit_jni_state);
    PortMultiplayer::StartJoinSession(to_std_string(env, host), port, to_std_string(env, player_name));
}

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeLeave(JNIEnv* env,
                                                                                            jobject /* thiz */)
{
    ensure_bridge(env);
    PortMultiplayer::SetSessionEventCallback(emit_jni_state);
    PortMultiplayer::StopSession();
}

JNIEXPORT void JNICALL Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeStartMatch(JNIEnv* /* env */,
                                                                                                 jobject /* thiz */)
{
}

JNIEXPORT jstring JNICALL
Java_com_gta2_android_mods_reg2multiplayer_Reg2MultiplayerBridge_nativeScoreboardText(JNIEnv* env, jobject /* thiz */)
{
    std::string out;
    PortMultiplayer::FormatScoreboard(out);
    return env->NewStringUTF(out.c_str());
}

JNIEXPORT void JNICALL Java_com_gta2_android_mods_reg2multiplayer_Reg2MultiplayerBridge_nativeSetOverlayOpen(
    JNIEnv* /* env */, jobject /* thiz */, jboolean open)
{
    PortMultiplayer::SetOverlayOpen(open == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_gta2_android_mods_reg2multiplayer_Reg2MultiplayerBridge_nativeSendChat(
    JNIEnv* env, jobject /* thiz */, jstring text)
{
    PortMultiplayer::SendChatMessage(to_std_string(env, text));
}

} // namespace

namespace PortMultiplayer
{

bool RegisterNatives(JNIEnv* env)
{
    jclass cls = env->FindClass("com/gta2/android/mods/reg2multiplayer/Reg2MultiplayerBridge");
    if (cls == nullptr)
    {
        return false;
    }
    static const JNINativeMethod kMethods[] = {
        {"nativeHost", "(ILjava/lang/String;)V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeHost)},
        {"nativeJoin", "(Ljava/lang/String;ILjava/lang/String;)V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeJoin)},
        {"nativeLeave", "()V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeLeave)},
        {"nativeStartMatch", "()V",
         reinterpret_cast<void*>(Java_com_gta2_android_port_multiplayer_MultiplayerBridge_nativeStartMatch)},
        {"nativeScoreboardText", "()Ljava/lang/String;",
         reinterpret_cast<void*>(
             Java_com_gta2_android_mods_reg2multiplayer_Reg2MultiplayerBridge_nativeScoreboardText)},
        {"nativeSetOverlayOpen", "(Z)V",
         reinterpret_cast<void*>(
             Java_com_gta2_android_mods_reg2multiplayer_Reg2MultiplayerBridge_nativeSetOverlayOpen)},
        {"nativeSendChat", "(Ljava/lang/String;)V",
         reinterpret_cast<void*>(Java_com_gta2_android_mods_reg2multiplayer_Reg2MultiplayerBridge_nativeSendChat)},
    };
    const jint rc = env->RegisterNatives(cls, kMethods, sizeof(kMethods) / sizeof(kMethods[0]));
    env->DeleteLocalRef(cls);
    return rc == JNI_OK;
}

} // namespace PortMultiplayer
