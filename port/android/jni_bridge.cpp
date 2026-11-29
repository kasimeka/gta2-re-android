// Android JNI bridge for native GTA2 engine.
#include <jni.h>
#include <android/log.h>
#include <unistd.h>
#include <string>
#include <cstring>
#include <cmath>
#include <windows.h>

#include "winmain.hpp"
#include "Game.hpp"
#include "Player.hpp"
#include "Ped.hpp"
#include "char.hpp"
#include "sprite.hpp"
#include "render/gl_renderer.h"
#include "dual-screen/dual_screen.h"
#include "audio/audio_android.h"
#if GTA2_FANCY_LIGHTING
#include "lighting.hpp"
#endif

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "GTA2_JNI", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GTA2_JNI", __VA_ARGS__)

int __stdcall WinMain_5E53F0(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd);
void __stdcall Init_FrameRateLightingAndExplodingScores_5D8EB0();
extern "C" int Gta2Port_RunLoopSlice();
extern "C" void Gta2Port_StaticInit();

extern "C" void gta2_port_key(int scancode, int vk, int down, int ch);
extern "C" void gta2_port_release_all_keys();
extern "C" int gta2_port_set_view_width(int width);
extern "C" int gta2_port_get_view_width();
extern "C" void Gta2Port_SetFrameLayout(int32_t width, int32_t hudOffsetX);
extern "C" void gta2_port_set_camera(int mode, float heightBias);
extern "C" void gta2_port_set_interpolation(int on);
extern "C" void gta2_port_set_hud_edges(int on);
extern "C" float gGta2PortHudScale = 1.0f;
extern "C" void gta2_port_reg_set_dword(const char* path, const char* name, DWORD value);
extern "C" void gta2_port_reg_set_string(const char* path, const char* name, const char* value);

namespace
{
constexpr int kRunning = 0x7FFFFFFF;
bool gEngineStarted = false;
bool gPaused = false;
bool gExited = false;
std::string gGameDir;

// Modern 8-way on-foot stick state (synthesizes standard DIK_LEFT/RIGHT/UP keys)
float gModernStickX = 0.0f;
float gModernStickY = 0.0f;
bool gModernStickActive = false;
bool gRevHeld = false;
bool gSynthLeft = false;
bool gSynthRight = false;
bool gSynthUp = false;

// Push-based control mode callback (no Kotlin polling)
JavaVM* gJvm = nullptr;
jclass gEngineClass = nullptr;
jmethodID gOnControlModeChanged = nullptr;
jmethodID gOnOpenManager = nullptr;
jmethodID gOnHudContentChanged = nullptr;
int gLastPushedControlMode = -1;
float gSentContentLeft = -2.0f;
float gSentContentRight = -2.0f;

void NotifyHudContentIfChanged(JNIEnv* env)
{
    if (!gEngineClass || !gOnHudContentChanged)
    {
        return;
    }
    float left = -1.0f;
    float right = -1.0f;
    gta2_gl_hud_content_bottoms(&left, &right);
    if (std::fabs(left - gSentContentLeft) < 1.0f && std::fabs(right - gSentContentRight) < 1.0f)
    {
        return;
    }
    gSentContentLeft = left;
    gSentContentRight = right;
    env->CallStaticVoidMethod(gEngineClass, gOnHudContentChanged, static_cast<jfloat>(left), static_cast<jfloat>(right));
}

void NotifyControlModeIfChanged(JNIEnv* env)
{
    if (!gEngineClass || !gOnControlModeChanged)
    {
        return;
    }
    int mode = 0; // MENU
    if (gGame_0x40_67E008)
    {
        Ped* ped = gGame_0x40_67E008->field_38_local_player
                       ? gGame_0x40_67E008->field_38_local_player->field_2C4_player_ped
                       : nullptr;
        mode = (ped && ped->field_16C_car != nullptr) ? 2 : 1; // IN_CAR : ON_FOOT
    }
    if (mode != gLastPushedControlMode)
    {
        gLastPushedControlMode = mode;
        env->CallStaticVoidMethod(gEngineClass, gOnControlModeChanged, static_cast<jint>(mode));
    }
}

void SetSynthDirs(bool left, bool right, bool up)
{
    if (left != gSynthLeft)
    {
        gSynthLeft = left;
        gta2_port_key(0xCB, 0x25, left ? 1 : 0, 0);
    }
    if (right != gSynthRight)
    {
        gSynthRight = right;
        gta2_port_key(0xCD, 0x27, right ? 1 : 0, 0);
    }
    if (up != gSynthUp)
    {
        gSynthUp = up;
        gta2_port_key(0xC8, 0x26, up ? 1 : 0, 0);
    }
}

void UpdateModernStick()
{
    if (!gModernStickActive)
    {
        SetSynthDirs(false, false, false);
        return;
    }

    const float mag = sqrtf(gModernStickX * gModernStickX + gModernStickY * gModernStickY);
    if (mag < 0.20f)
    {
        SetSynthDirs(false, false, false);
        return;
    }

    // If in gameplay and local player is on foot (not in a car), steer toward stick angle + walk forward
    Ped* ped = (gGame_0x40_67E008 && gGame_0x40_67E008->field_38_local_player)
                   ? gGame_0x40_67E008->field_38_local_player->field_2C4_player_ped
                   : nullptr;
    if (ped && ped->field_16C_car == nullptr && ped->field_168_game_object && ped->field_168_game_object->field_80_sprite_ptr)
    {
        // Ang16: 0..1439, CCW: 0 = South (down), 360 = East (right), 720 = North (up), 1080 = West (left)
        const float rad = atan2f(gModernStickX, gModernStickY);
        int target = static_cast<int>(roundf(rad * (720.0f / 3.14159265f))) % 1440;
        if (target < 0) target += 1440;

        int cur = static_cast<int>(ped->field_168_game_object->field_80_sprite_ptr->field_0_rotation.rValue) % 1440;
        if (cur < 0) cur += 1440;

        int diff = target - cur;
        if (diff > 720) diff -= 1440;
        if (diff < -720) diff += 1440;

        constexpr int kTurnDeadzone = 40; // ~10 degrees
        const bool turnLeft = diff > kTurnDeadzone;
        const bool turnRight = diff < -kTurnDeadzone;
        const bool walkFwd = !gRevHeld && (diff > -360 && diff < 360);
        SetSynthDirs(turnLeft, turnRight, walkFwd);
    }
    else
    {
        // In car or menu: pure horizontal steering (Dreamcast-style, use GO/REV for gas/brake)
        SetSynthDirs(gModernStickX < -0.25f, gModernStickX > 0.25f, false);
    }
}

void SeedDefaultRegistry()
{
    const char* hkcu_screen = "hkcu\\software\\dma design ltd\\gta2\\screen";
    const char* hklm_screen = "hklm\\software\\dma design ltd\\gta2\\screen";
    const char* hkcu_sound = "hkcu\\software\\dma design ltd\\gta2\\sound";
    const char* hkcu_option = "hkcu\\software\\dma design ltd\\gta2\\option";
    const char* hkcu_control = "hkcu\\software\\dma design ltd\\gta2\\control";

    for (const char* screen : {hkcu_screen, hklm_screen})
    {
        gta2_port_reg_set_string(screen, "rendername", "d3ddll.dll");
        gta2_port_reg_set_string(screen, "videoname", "dmavideo.dll");
        gta2_port_reg_set_dword(screen, "window_width", 640);
        gta2_port_reg_set_dword(screen, "window_height", 480);
        gta2_port_reg_set_dword(screen, "full_width", 640);
        gta2_port_reg_set_dword(screen, "full_height", 480);
        gta2_port_reg_set_dword(screen, "start_mode", 0);
        gta2_port_reg_set_dword(screen, "lighting", 1);
        gta2_port_reg_set_dword(screen, "exploding_scores", 1);
        gta2_port_reg_set_dword(screen, "text_speed", 3);
        gta2_port_reg_set_dword(screen, "show_player_names", 1);
        gta2_port_reg_set_dword(screen, "gamma", 10);
        gta2_port_reg_set_dword(screen, "do_play_movie", 0);
    }

    gta2_port_reg_set_dword("hklm\\software\\freeloader.com\\gta2", "cityinstalled", 2);

    gta2_port_reg_set_dword(hkcu_sound, "sfxvolume", 100);
    gta2_port_reg_set_dword(hkcu_sound, "cdvolume", 80);
    gta2_port_reg_set_dword(hkcu_sound, "3dsound", 0);
    gta2_port_reg_set_dword(hkcu_sound, "do_audio", 1);

    gta2_port_reg_set_string(hkcu_option, "language", "e");

    // Default keyboard bindings (DIK scan codes)
    gta2_port_reg_set_dword(hkcu_control, "0", 0xC8); // Up
    gta2_port_reg_set_dword(hkcu_control, "1", 0xD0); // Down
    gta2_port_reg_set_dword(hkcu_control, "2", 0xCB); // Left
    gta2_port_reg_set_dword(hkcu_control, "3", 0xCD); // Right
    gta2_port_reg_set_dword(hkcu_control, "4", 0x1D); // Attack (LControl)
    gta2_port_reg_set_dword(hkcu_control, "5", 0x1C); // Enter/Exit (Enter)
    gta2_port_reg_set_dword(hkcu_control, "6", 0x39); // Handbrake/Jump (Space)
    gta2_port_reg_set_dword(hkcu_control, "7", 0x2C); // Prev weapon (Z)
    gta2_port_reg_set_dword(hkcu_control, "8", 0x2D); // Next weapon (X)
    gta2_port_reg_set_dword(hkcu_control, "9", 0x0F); // Special (Tab)
    gta2_port_reg_set_dword(hkcu_control, "10", 0x2A); // Special 2 (LShift)
}
} // namespace

extern "C" {

JNIEXPORT jint JNICALL Java_com_gta2_android_NativeEngine_nativeStart(JNIEnv* env, jobject thiz, jstring jGameDir)
{
    if (!gEngineClass)
    {
        env->GetJavaVM(&gJvm);
        jclass localCls = env->GetObjectClass(thiz);
        gEngineClass = static_cast<jclass>(env->NewGlobalRef(localCls));
        env->DeleteLocalRef(localCls);
        gOnControlModeChanged = env->GetStaticMethodID(gEngineClass, "onControlModeChanged", "(I)V");
        gOnOpenManager = env->GetStaticMethodID(gEngineClass, "onOpenGameSettings", "()V");
        gOnHudContentChanged = env->GetStaticMethodID(gEngineClass, "onHudContentChanged", "(FF)V");
    }
    if (gEngineStarted)
    {
        gLastPushedControlMode = -1;
        gta2_audio_set_paused(0);
        return 0;
    }

    const char* dir = env->GetStringUTFChars(jGameDir, nullptr);
    gGameDir = dir ? dir : "";
    env->ReleaseStringUTFChars(jGameDir, dir);

    if (chdir(gGameDir.c_str()) != 0)
    {
        LOGE("chdir failed for %s", gGameDir.c_str());
        return -1;
    }

    gta2_audio_init();
    SeedDefaultRegistry();
    Gta2Port_StaticInit();

    static char cmd[64] = "";
    const int r = WinMain_5E53F0(reinterpret_cast<HINSTANCE>(0x400000), nullptr, cmd, SW_SHOWNORMAL);
    if (r != kRunning)
    {
        LOGE("WinMain_5E53F0 exited early with %d", r);
        gExited = true;
        return r;
    }

    gEngineStarted = true;
    gExited = false;
    LOGI("GTA2 native engine started in %s", gGameDir.c_str());
    return 0;
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSurfaceCreated(JNIEnv*, jclass)
{
    gLastPushedControlMode = -1;
    gta2_gl_init();
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSurfaceChanged(JNIEnv*, jclass, jint w, jint h)
{
    gta2_gl_resize(w, h);
}

extern "C" uint32_t gta2_port_present_count();

JNIEXPORT jint JNICALL Java_com_gta2_android_NativeEngine_nativeDrawFrame(JNIEnv* env, jclass)
{
    if (!gEngineStarted || gPaused || gExited)
    {
        gta2_gl_re_present();
        return 0;
    }
    UpdateModernStick();
    if (gGame_0x40_67E008)
    {
        Gta2Port_SetFrameLayout(gta2_port_get_view_width(), 0);
    }
    const uint32_t before = gta2_port_present_count();
    const int r = Gta2Port_RunLoopSlice();
    NotifyControlModeIfChanged(env);
    NotifyHudContentIfChanged(env);
    if (gta2_port_present_count() == before)
    {
        gta2_gl_re_present();
    }
    if (r != -1)
    {
        LOGI("Gta2Port_RunLoopSlice exited with %d", r);
        gExited = true;
        return r;
    }
    return 0;
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetKey(JNIEnv*, jclass, jint scancode, jint vk, jboolean down, jint ch)
{
    if (scancode == 0xD0)
    {
        gRevHeld = (down != 0);
    }
    gta2_port_key(scancode, vk, down ? 1 : 0, ch);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeReleaseAllKeys(JNIEnv*, jclass)
{
    gModernStickActive = false;
    gRevHeld = false;
    gSynthLeft = gSynthRight = gSynthUp = false;
    gta2_port_release_all_keys();
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetModernStick(JNIEnv*, jclass, jfloat dx, jfloat dy, jboolean active)
{
    gModernStickX = dx;
    gModernStickY = dy;
    gModernStickActive = (active != 0);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetPaused(JNIEnv*, jclass, jboolean paused)
{
    if (gPaused && !paused && gEngineStarted)
    {
        ResetFrameTimer_4DA830();
    }
    gPaused = paused;
    if (gEngineStarted)
    {
        gta2_audio_set_paused(paused ? 1 : 0);
    }
}

JNIEXPORT jint JNICALL Java_com_gta2_android_NativeEngine_nativeSetViewWidth(JNIEnv*, jclass, jint width)
{
    return gta2_port_set_view_width(width);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetCamera(JNIEnv*, jclass, jint mode, jfloat heightBias)
{
    gta2_port_set_camera(mode, heightBias);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetInterpolation(JNIEnv*, jclass, jboolean on)
{
    gta2_port_set_interpolation(on ? 1 : 0);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetHudEdges(JNIEnv*, jclass, jboolean on)
{
    gta2_port_set_hud_edges(on ? 1 : 0);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetDualScreen(JNIEnv*, jclass, jboolean on)
{
    gta2_gl_set_dual_screen(on ? 1 : 0);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetDualScreenPanels(
    JNIEnv*, jclass, jfloat leftL, jfloat leftT, jfloat leftR, jfloat leftB, jfloat rightL, jfloat rightT, jfloat rightR, jfloat rightB)
{
    gta2_gl_set_dual_screen_panels(leftL, leftT, leftR, leftB, rightL, rightT, rightR, rightB);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetViewportHudScale(JNIEnv*, jclass, jfloat scale)
{
    gta2_gl_set_viewport_hud_scale(scale);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetHudScale(JNIEnv*, jclass, jfloat scale)
{
    const float clamped = scale < 0.5f ? 0.5f : scale > 3.0f ? 3.0f : scale;
    if (clamped != gGta2PortHudScale)
    {
        gta2_gl_reset_hud_content();
    }
    gGta2PortHudScale = clamped;
    if (gGame_0x40_67E008)
    {
        gGame_0x40_67E008->SetScreenSize_4B8E00(gta2_port_get_view_width(), 480);
    }
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeSetMasterVolume(JNIEnv*, jclass, jint vol)
{
    gta2_audio_set_master_volume(vol);
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeApplyManagerSettings(
    JNIEnv*, jclass,
    jint lighting, jint explodingScores, jint maxFrameRate,
    jint showPlayerNames, jint textSpeed, jint gamma,
    jint sfxVol, jint cdVol, jint do3dSound, jint playMovie,
    jint fancyLighting, jint dayNightCycle)
{
#if GTA2_FANCY_LIGHTING
    PortLighting::SetFancyLightingEnabled(fancyLighting != 0);
    PortLighting::SetDayNightCycleEnabled(dayNightCycle != 0);
#else
    (void)fancyLighting;
    (void)dayNightCycle;
#endif
    const char* screen = "hkcu\\software\\dma design ltd\\gta2\\screen";
    const char* sound = "hkcu\\software\\dma design ltd\\gta2\\sound";
    gta2_port_reg_set_dword(screen, "lighting", static_cast<DWORD>(lighting));
    gta2_port_reg_set_dword(screen, "exploding_on", static_cast<DWORD>(explodingScores));
    gta2_port_reg_set_dword(screen, "max_frame_rate", static_cast<DWORD>(maxFrameRate));
    gta2_port_reg_set_dword(screen, "show_player_names", static_cast<DWORD>(showPlayerNames));
    gta2_port_reg_set_dword(screen, "text_speed", static_cast<DWORD>(textSpeed));
    gta2_port_reg_set_dword(screen, "gamma", static_cast<DWORD>(gamma));
    gta2_port_reg_set_dword(screen, "do_play_movie", static_cast<DWORD>(playMovie));

    gta2_port_reg_set_dword(sound, "SFXVol", static_cast<DWORD>(sfxVol));
    gta2_port_reg_set_dword(sound, "CDVol", static_cast<DWORD>(cdVol));
    gta2_port_reg_set_dword(sound, "do_3d_sound", static_cast<DWORD>(do3dSound));

    if (gEngineStarted)
    {
        Init_FrameRateLightingAndExplodingScores_5D8EB0();
    }
}

extern "C" int gta2_unpack_installer_exe(const char* exePath, const char* outDir);

JNIEXPORT jint JNICALL Java_com_gta2_android_NativeEngine_nativeUnpackInstaller(
    JNIEnv* env, jclass, jstring exePathJ, jstring outDirJ)
{
    const char* exePath = env->GetStringUTFChars(exePathJ, nullptr);
    const char* outDir = env->GetStringUTFChars(outDirJ, nullptr);
    int res = gta2_unpack_installer_exe(exePath, outDir);
    env->ReleaseStringUTFChars(exePathJ, exePath);
    env->ReleaseStringUTFChars(outDirJ, outDir);
    return res;
}

JNIEXPORT void JNICALL Java_com_gta2_android_NativeEngine_nativeShutdown(JNIEnv*, jclass)
{
    gta2_audio_shutdown();
    gta2_gl_shutdown();
}

} // extern "C"

extern "C" void gta2_port_open_manager_ui()
{
    if (!gJvm || !gEngineClass || !gOnOpenManager)
    {
        return;
    }
    gta2_port_release_all_keys();
    gPaused = true;
    JNIEnv* env = nullptr;
    if (gJvm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK && env)
    {
        env->CallStaticVoidMethod(gEngineClass, gOnOpenManager);
    }
}
