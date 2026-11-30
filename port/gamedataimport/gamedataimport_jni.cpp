// Unpacks the InstallShield installer into the game data folder.
#include "common/jni_registry.h"
#include "gamedataimport/gamedataimport.h"
#include "gamedataimport/unshield_unpack.h"

#include <jni.h>
#include <expected>
#include <string>

namespace
{
// The result crosses as a tag and one int: true with the file count in outcome[0], or false with the UnpackError id.
auto UnpackInstallerNative(JNIEnv* env, jobject /*unused*/, jstring exePath, jstring outDir, jintArray outcome)
    -> jboolean
{
    GTA2_ASSERT(env->GetArrayLength(outcome) == 1, "unpack outcome must hold exactly one int");
    const std::string exe = Jni::ToString(env, exePath);
    const std::string out = Jni::ToString(env, outDir);
    const std::expected<int, PortGameDataImport::UnpackError> result =
        PortGameDataImport::UnpackInstaller(exe.c_str(), out.c_str());
    const jint value = result ? *result : static_cast<jint>(result.error());
    env->SetIntArrayRegion(outcome, 0, 1, &value);
    return result.has_value() ? JNI_TRUE : JNI_FALSE;
}
} // namespace

namespace PortGameDataImport
{
auto RegisterNatives(JNIEnv* env) -> bool
{
    static const JNINativeMethod kMethods[] = {
        {"unpackInstaller", "(Ljava/lang/String;Ljava/lang/String;[I)Z",
         reinterpret_cast<void*>(UnpackInstallerNative)},
    };
    return Jni::RegisterNatives(env, "com/gta2/android/gamedataimport/GameDataImportNative", kMethods);
}
} // namespace PortGameDataImport
