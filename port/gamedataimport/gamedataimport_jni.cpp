// Unpacks the InstallShield installer into the game data folder.
#include "common/jni_registry.h"

#include <string>

extern "C" int gta2_unpack_installer_exe(const char* exePath, const char* outDir);

namespace
{
jint UnpackInstaller(JNIEnv* env, jobject, jstring exePath, jstring outDir)
{
    const std::string exe = Jni::ToString(env, exePath);
    const std::string out = Jni::ToString(env, outDir);
    return gta2_unpack_installer_exe(exe.c_str(), out.c_str());
}
} // namespace

namespace PortGameDataImport
{
bool RegisterNatives(JNIEnv* env)
{
    static const JNINativeMethod kMethods[] = {
        {"unpackInstaller", "(Ljava/lang/String;Ljava/lang/String;)I", reinterpret_cast<void*>(UnpackInstaller)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/gamedataimport/GameDataImportNative", kMethods);
}
} // namespace PortGameDataImport
