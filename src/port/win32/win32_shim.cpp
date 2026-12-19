// The Win32 surface gta2_re uses, implemented for the single Android GL surface.
//
// One window, one message queue fed by the controls slice, an in-memory registry
// (seeded at engine start by the settings slice), and LoadLibrary/GetProcAddress
// that hand out the port's renderer (gbh_*) and video (Vid_*) functions.
#include <cctype>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdarg>
#include <windows.h>
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <vector>

#include "common/fixed_ring.h"
#include "common/log.h"
#include "common/port_api.h"
#include "ImGuiDebug.hpp"

// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr,cppcoreguidelines-pro-type-vararg,modernize-use-std-print,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-avoid-c-arrays,bugprone-easily-swappable-parameters):
// the Win32 C API: raw buffers, handles as integers, printf-style calls, fixed signatures

namespace
{
struct WindowClass
{
    WNDPROC proc = nullptr;
};
// Built on first use, like Registry(): upstream global constructors may run before this file's globals exist.
auto Classes() -> std::map<std::string, WindowClass>&
{
    static std::map<std::string, WindowClass> classes;
    return classes;
}
WNDPROC gWndProc = nullptr;
// Fake handles the shim hands out: the game only compares and passes them back.
const auto kMainWindow = reinterpret_cast<HWND>(0x1000);
constexpr uintptr_t kMutexHandle = 0x2000;
constexpr uintptr_t kD3dDllModule = 0x3001;
constexpr uintptr_t kDmaVideoModule = 0x3002;
constexpr uintptr_t kCursorHandle = 0x4000;
constexpr uintptr_t kIconHandle = 0x4001;
constexpr uintptr_t kScreenDc = 0x5000;
// ShellExecute returns an HINSTANCE of at most 32 on failure.
constexpr uintptr_t kShellExecuteFileNotFound = 2;
// The desktop the game is told about.
constexpr int kDesktopWidth = 1920;
constexpr int kDesktopHeight = 1080;
constexpr int kDesktopBits = 32;
// The game window, the 640x480 reference size.
constexpr int kRefWindowWidth = 640;
constexpr int kRefWindowHeight = 480;
bool gWindowAlive = false;
// SetWindowLongA indices: the negative GWL_* fields down to GWL_USERDATA (-21) and the first window extra bytes.
constexpr int kWindowLongMin = -32;
constexpr int kWindowLongEnd = 32;
std::array<LONG, kWindowLongEnd - kWindowLongMin> gWindowLongs{};
int gCursorCount = 0;
bool gShown = false;
FixedRing<MSG, kMaxMessages> gQueue;
Win32Shim::ExportLookup gExportLookup = nullptr;
constexpr uint16_t kUsEnglish = 0x0409;
uint16_t gKeyboardLayout = kUsEnglish;

auto Lower(const char* text) -> std::string
{
    std::string r = (text != nullptr) ? text : "";
    std::ranges::transform(
        r, r.begin(), [](char character) { return static_cast<char>(tolower(static_cast<unsigned char>(character))); });
    return r;
}

auto Send(UINT msg, WPARAM wParam, LPARAM lParam) -> LRESULT
{
    return (gWndProc != nullptr) && gWindowAlive ? gWndProc(kMainWindow, msg, wParam, lParam) : 0;
}

struct RegValue
{
    DWORD type = REG_NONE;
    std::vector<BYTE> data;
};
// Built on first use: upstream global constructors (cSampleManager) call the registry before this file's globals exist.
auto Registry() -> std::map<std::string, std::map<std::string, RegValue>>&
{
    static std::map<std::string, std::map<std::string, RegValue>> registry;
    return registry;
}
auto OpenKeys() -> std::map<uintptr_t, std::string>&
{
    static std::map<uintptr_t, std::string> openKeys;
    return openKeys;
}
// Opened registry keys get handles from here up, below the predefined roots.
constexpr uintptr_t kFirstOpenKey = 0x100;
uintptr_t gNextKey = kFirstOpenKey;

// The predefined roots' handles, HKEY_CLASSES_ROOT (0x80000000) onwards, and their path names.
constexpr uintptr_t kFirstRootKey = 0x80000000;
constexpr std::array<const char*, 4> kRootNames = {"hkcr", "hkcu", "hklm", "hku"};

auto RootName(HKEY root) -> std::string
{
    const auto handle = reinterpret_cast<uintptr_t>(root);
    if (handle >= kFirstRootKey && handle - kFirstRootKey < kRootNames.size())
    {
        return kRootNames[handle - kFirstRootKey];
    }
    auto found = OpenKeys().find(handle);
    return found != OpenKeys().end() ? found->second : std::string();
}

auto KeyPath(HKEY root, const char* sub) -> std::string
{
    std::string path = RootName(root);
    std::string key = Lower(sub);
    std::ranges::replace(key, '/', '\\');
    if (!key.empty())
    {
        path += "\\" + key;
    }
    return path;
}

auto NewHandle(const std::string& path) -> HKEY
{
    const uintptr_t h = gNextKey++;
    OpenKeys()[h] = path;
    return reinterpret_cast<HKEY>(h);
}
} // namespace

extern "C" {

void gta2_port_reg_set_dword(const char* path, const char* name, DWORD value)
{
    RegValue& v = Registry()[Lower(path)][Lower(name)];
    v.type = REG_DWORD;
    v.data.assign(reinterpret_cast<BYTE*>(&value), reinterpret_cast<BYTE*>(&value) + 4);
}

void gta2_port_reg_set_string(const char* path, const char* name, const char* value)
{
    RegValue& v = Registry()[Lower(path)][Lower(name)];
    v.type = REG_SZ;
    v.data.assign(value, value + strlen(value) + 1);
}

void gta2_port_set_keyboard_layout(uint16_t languageId)
{
    gKeyboardLayout = languageId;
}

// Some settings are flags by presence alone (the game's "do_3d_sound"), so turning them off removes them.
void gta2_port_reg_delete(const char* path, const char* name)
{
    auto key = Registry().find(Lower(path));
    if (key != Registry().end())
    {
        key->second.erase(Lower(name));
    }
}

void gta2_port_post_message(UINT msg, WPARAM wParam, LPARAM lParam)
{
    MSG message = {};
    message.hwnd = kMainWindow;
    message.message = msg;
    message.wParam = wParam;
    message.lParam = lParam;
    message.time = static_cast<DWORD>(gta2_port_now_ms());
    const bool queued = gQueue.TryPush(message);
    GTA2_ASSERT(queued, "message 0x%x past kMaxMessages (%zu): the game stopped reading its messages", msg,
                kMaxMessages);
}

auto timeGetTime(void) -> DWORD
{
    return static_cast<DWORD>(gta2_port_now_ms());
}
auto GetTickCount(void) -> DWORD
{
    return timeGetTime();
}
void Sleep(DWORD /*unused*/)
{
    // The engine runs one loop slice per GL frame and must not block; callers only use Sleep to yield.
}
// The performance counter ticks in microseconds.
constexpr double kCounterTicksPerMs = 1000.0;
constexpr LONGLONG kCounterTicksPerSecond = 1000000;
auto QueryPerformanceCounter(LARGE_INTEGER* counter) -> BOOL
{
    counter->QuadPart = static_cast<LONGLONG>(gta2_port_now_ms() * kCounterTicksPerMs);
    return TRUE;
}
auto QueryPerformanceFrequency(LARGE_INTEGER* frequency) -> BOOL
{
    frequency->QuadPart = kCounterTicksPerSecond;
    return TRUE;
}
auto GetLastError(void) -> DWORD
{
    return 0;
}
void SetLastError(DWORD /*unused*/)
{
}
void OutputDebugStringA(LPCSTR text)
{
    fprintf(stderr, "%s", text);
}
auto MessageBoxA(HWND /*unused*/, LPCSTR text, LPCSTR caption, UINT /*unused*/) -> int
{
    fprintf(stderr, "[MessageBox] %s: %s\n", (caption != nullptr) ? caption : "", (text != nullptr) ? text : "");
    PortLog::Print(PortLog::Level::Info, "GTA2", "MsgBox: %s - %s", (caption != nullptr) ? caption : "",
                   (text != nullptr) ? text : "");
    return IDOK;
}
auto CoInitialize(LPVOID /*unused*/) -> HRESULT
{
    return S_OK;
}
void CoUninitialize(void)
{
}
auto CreateMutexA(LPSECURITY_ATTRIBUTES /*unused*/, BOOL /*unused*/, LPCSTR /*unused*/) -> HANDLE
{
    return reinterpret_cast<HANDLE>(kMutexHandle);
}
auto OpenMutexA(DWORD /*unused*/, BOOL /*unused*/, LPCSTR /*unused*/) -> HANDLE
{
    return nullptr; // no other instance is running
}
auto ReleaseMutex(HANDLE /*unused*/) -> BOOL
{
    return TRUE;
}
auto CloseHandle(HANDLE /*unused*/) -> BOOL
{
    return TRUE;
}
auto GetComputerNameA(LPSTR buf, LPDWORD size) -> BOOL
{
    const char name[] = "ANDROID";
    if (*size < sizeof(name))
    {
        return FALSE;
    }
    memcpy(buf, name, sizeof(name));
    *size = sizeof(name) - 1;
    return TRUE;
}
auto GetKeyboardLayoutNameA(LPSTR buf) -> BOOL
{
    // A KLID: eight hex digits, the language id in the low four.
    snprintf(buf, KL_NAMELENGTH, "%08X", static_cast<unsigned>(gKeyboardLayout));
    return TRUE;
}
auto ShellExecuteA(HWND /*unused*/, LPCSTR /*unused*/, LPCSTR file, LPCSTR /*unused*/, LPCSTR /*unused*/,
                   INT /*unused*/) -> HINSTANCE
{
    fprintf(stderr, "ShellExecute(%s) is not available on Android\n", (file != nullptr) ? file : "");
    return reinterpret_cast<HINSTANCE>(kShellExecuteFileNotFound);
}
auto wsprintfA(LPSTR buf, LPCSTR fmt, ...) -> int
{
    va_list args;
    va_start(args, fmt);
    const int n = vsprintf(buf, fmt, args);
    va_end(args);
    return n;
}
auto wvsprintfA(LPSTR buf, LPCSTR fmt, va_list args) -> int
{
    return vsprintf(buf, fmt, args);
}

auto LoadLibraryA(LPCSTR name) -> HMODULE
{
    const std::string n = Lower(name);
    if (n == "d3ddll.dll" || n == "dmavideo.dll")
    {
        return reinterpret_cast<HMODULE>(n == "d3ddll.dll" ? kD3dDllModule : kDmaVideoModule);
    }
    fprintf(stderr, "LoadLibrary(%s): not available\n", name);
    return nullptr;
}
auto FreeLibrary(HMODULE /*unused*/) -> BOOL
{
    return TRUE;
}
auto GetProcAddress(HMODULE module, LPCSTR name) -> FARPROC
{
    GTA2_ASSERT(gExportLookup != nullptr, "GetProcAddress(%s) before the host set the export lookup", name);
    FARPROC proc = gExportLookup(name);
    if (proc == nullptr)
    {
        fprintf(stderr, "GetProcAddress(%p, %s): not exported by the port\n", static_cast<const void*>(module), name);
    }
    return proc;
}

auto RegisterClassA(const WNDCLASSA* windowClass) -> ATOM
{
    Classes()[Lower(windowClass->lpszClassName)].proc = windowClass->lpfnWndProc;
    return 1;
}
auto CreateWindowExA(DWORD /*unused*/, LPCSTR cls, LPCSTR /*unused*/, DWORD /*unused*/, int /*unused*/, int /*unused*/,
                     int /*unused*/, int /*unused*/, HWND /*unused*/, HMENU /*unused*/, HINSTANCE /*unused*/,
                     LPVOID /*unused*/) -> HWND
{
    gWndProc = Classes()[Lower(cls)].proc;
    gWindowAlive = true;
    Send(WM_CREATE, 0, 0);
    return kMainWindow;
}
auto DestroyWindow(HWND /*unused*/) -> BOOL
{
    if (gWindowAlive)
    {
        Send(WM_DESTROY, 0, 0);
        gWindowAlive = false;
    }
    return TRUE;
}
auto ShowWindow(HWND /*unused*/, int cmd) -> BOOL
{
    if (cmd == SW_HIDE || cmd == SW_MINIMIZE || cmd == SW_SHOWMINNOACTIVE || cmd == SW_SHOWMINIMIZED)
    {
        // Android owns the window; the game asks to minimise on focus loss, which is ignored.
        return TRUE;
    }
    // As on Windows, activation messages are sent only when the window becomes
    // visible/active, not on every ShowWindow call (the game calls ShowWindow
    // from its own activation handler).
    if (!gShown)
    {
        gShown = true;
        Send(WM_SHOWWINDOW, TRUE, 0);
        Send(WM_ACTIVATEAPP, TRUE, 0);
        Send(WM_ACTIVATE, WA_ACTIVE, 0);
        Send(WM_SETFOCUS, 0, 0);
        Send(WM_SIZE, SIZE_RESTORED, MAKELONG(640, 480));
    }
    return TRUE;
}
auto UpdateWindow(HWND /*unused*/) -> BOOL
{
    return TRUE;
}
auto SetForegroundWindow(HWND /*unused*/) -> BOOL
{
    return TRUE;
}
auto FindWindowExA(HWND /*unused*/, HWND /*unused*/, LPCSTR /*unused*/, LPCSTR /*unused*/) -> HWND
{
    return nullptr;
}
auto SetWindowPos(HWND /*unused*/, HWND /*unused*/, int /*unused*/, int /*unused*/, int /*unused*/, int /*unused*/,
                  UINT /*unused*/) -> BOOL
{
    return TRUE;
}
auto GetWindowRect(HWND /*unused*/, LPRECT r) -> BOOL
{
    r->left = r->top = 0;
    r->right = kRefWindowWidth;
    r->bottom = kRefWindowHeight;
    return TRUE;
}
auto GetClientRect(HWND /*unused*/, LPRECT r) -> BOOL
{
    return GetWindowRect(nullptr, r);
}
auto SetWindowLongA(HWND /*unused*/, int index, LONG value) -> LONG
{
    GTA2_ASSERT(index >= kWindowLongMin && index < kWindowLongEnd, "SetWindowLongA index %d outside %d..%d", index,
                kWindowLongMin, kWindowLongEnd - 1);
    const auto slot = static_cast<size_t>(index - kWindowLongMin);
    const LONG old = gWindowLongs[slot];
    gWindowLongs[slot] = value;
    return old;
}
auto DefWindowProcA(HWND /*unused*/, UINT msg, WPARAM /*unused*/, LPARAM /*unused*/) -> LRESULT
{
    if (msg == WM_CLOSE)
    {
        DestroyWindow(kMainWindow);
    }
    return 0;
}
auto PeekMessageA(LPMSG msg, HWND /*unused*/, UINT /*unused*/, UINT /*unused*/, UINT remove) -> BOOL
{
    if (gQueue.Empty())
    {
        return FALSE;
    }
    *msg = gQueue[0];
    if (remove & PM_REMOVE)
    {
        gQueue.PopFront(1);
    }
    return TRUE;
}
auto TranslateMessage(const MSG* /*unused*/) -> BOOL
{
    return TRUE; // the controls slice posts WM_CHAR itself
}
auto DispatchMessageA(const MSG* msg) -> LRESULT
{
    return Send(msg->message, msg->wParam, msg->lParam);
}
auto PostMessageA(HWND /*unused*/, UINT msg, WPARAM wParam, LPARAM lParam) -> BOOL
{
    gta2_port_post_message(msg, wParam, lParam);
    return TRUE;
}
void PostQuitMessage(int code)
{
    gta2_port_post_message(WM_QUIT, static_cast<WPARAM>(code), 0);
}
auto ShowCursor(BOOL show) -> int
{
    gCursorCount += (show != 0) ? 1 : -1;
    return gCursorCount;
}
auto LoadCursorA(HINSTANCE /*unused*/, LPCSTR /*unused*/) -> HCURSOR
{
    return reinterpret_cast<HCURSOR>(kCursorHandle);
}
auto LoadIconA(HINSTANCE /*unused*/, LPCSTR /*unused*/) -> HICON
{
    return reinterpret_cast<HICON>(kIconHandle);
}
auto GetSystemMetrics(int index) -> int
{
    switch (index)
    {
    case SM_CXSCREEN:
        return kDesktopWidth;
    case SM_CYSCREEN:
        return kDesktopHeight;
    default:
        return 0;
    }
}
auto GetDC(HWND /*unused*/) -> HDC
{
    return reinterpret_cast<HDC>(kScreenDc);
}
auto ReleaseDC(HWND /*unused*/, HDC /*unused*/) -> int
{
    return 1;
}
auto GetDeviceCaps(HDC /*unused*/, int index) -> int
{
    switch (index)
    {
    case BITSPIXEL:
        return kDesktopBits;
    case HORZRES:
        return kDesktopWidth;
    case VERTRES:
        return kDesktopHeight;
    default:
        return 0;
    }
}

auto RegOpenKeyExA(HKEY root, LPCSTR sub, DWORD /*unused*/, REGSAM /*unused*/, PHKEY out) -> LONG
{
    const std::string path = KeyPath(root, sub);
    if (!Registry().contains(path))
    {
        return ERROR_FILE_NOT_FOUND;
    }
    *out = NewHandle(path);
    return ERROR_SUCCESS;
}
auto RegOpenKeyA(HKEY root, LPCSTR sub, PHKEY out) -> LONG
{
    return RegOpenKeyExA(root, sub, 0, KEY_ALL_ACCESS, out);
}
auto RegCreateKeyExA(HKEY root, LPCSTR sub, DWORD /*unused*/, LPSTR /*unused*/, DWORD /*unused*/, REGSAM /*unused*/,
                     LPSECURITY_ATTRIBUTES /*unused*/, PHKEY out, LPDWORD disp) -> LONG
{
    const std::string path = KeyPath(root, sub);
    const bool existed = Registry().contains(path);
    Registry()[path];
    *out = NewHandle(path);
    if (disp != nullptr)
    {
        *disp = existed ? REG_OPENED_EXISTING_KEY : REG_CREATED_NEW_KEY;
    }
    return ERROR_SUCCESS;
}
auto RegCloseKey(HKEY key) -> LONG
{
    OpenKeys().erase(reinterpret_cast<uintptr_t>(key));
    return ERROR_SUCCESS;
}
auto RegQueryValueExA(HKEY key, LPCSTR name, LPDWORD /*unused*/, LPDWORD type, LPBYTE data, LPDWORD size) -> LONG
{
    auto k = Registry().find(RootName(key));
    if (k == Registry().end())
    {
        return ERROR_FILE_NOT_FOUND;
    }
    auto v = k->second.find(Lower(name));
    if (v == k->second.end())
    {
        return ERROR_FILE_NOT_FOUND;
    }
    if (type != nullptr)
    {
        *type = v->second.type;
    }
    const auto needed = static_cast<DWORD>(v->second.data.size());
    if (data != nullptr)
    {
        if ((size == nullptr) || *size < needed)
        {
            if (size != nullptr)
            {
                *size = needed;
            }
            return ERROR_MORE_DATA;
        }
        memcpy(data, v->second.data.data(), needed);
    }
    if (size != nullptr)
    {
        *size = needed;
    }
    return ERROR_SUCCESS;
}
auto RegSetValueExA(HKEY key, LPCSTR name, DWORD /*unused*/, DWORD type, const BYTE* data, DWORD size) -> LONG
{
    RegValue& v = Registry()[RootName(key)][Lower(name)];
    v.type = type;
    v.data.assign(data, data + size);
    return ERROR_SUCCESS;
}
auto RegDeleteValueA(HKEY key, LPCSTR name) -> LONG
{
    auto k = Registry().find(RootName(key));
    if (k == Registry().end() || (k->second.erase(Lower(name)) == 0U))
    {
        return ERROR_FILE_NOT_FOUND;
    }
    return ERROR_SUCCESS;
}

auto CoCreateInstance(REFCLSID, void* /*unused*/, DWORD /*unused*/, REFIID, LPVOID* ppv) -> HRESULT
{
    if (ppv != nullptr)
    {
        *ppv = nullptr;
    }
    return -1;
}

auto GetDriveTypeA(LPCSTR /*unused*/) -> UINT
{
    return 3; // DRIVE_FIXED
}

// WideCharToMultiByte keeps 7-bit ASCII only.
constexpr wchar_t kAsciiMask = 0x7F;
auto WideCharToMultiByte(UINT /*unused*/, DWORD /*unused*/, LPCWSTR src, int srcLen, LPSTR dst, int dstLen,
                         LPCSTR /*unused*/, LPBOOL /*unused*/) -> int
{
    if (src == nullptr)
    {
        return 0;
    }
    int n = 0;
    while ((srcLen < 0 ? src[n] != 0 : n < srcLen))
    {
        if ((dst != nullptr) && dstLen > 0 && n < dstLen)
        {
            dst[n] = static_cast<char>(src[n] & kAsciiMask);
        }
        ++n;
    }
    if (srcLen < 0)
    {
        if ((dst != nullptr) && dstLen > 0 && n < dstLen)
        {
            dst[n] = 0;
        }
        ++n;
    }
    return n;
}

auto lstrcatA(LPSTR dst, LPCSTR src) -> LPSTR
{
    return strcat(dst, src);
}

} // extern "C"

// The game's begin-scene callback for its ImGui debug overlay, which the port does not build.
void ImGuiDebugDraw()
{
}

void Win32Shim::SetExportLookup(ExportLookup lookup)
{
    GTA2_ASSERT(lookup != nullptr, "the host passed no export lookup");
    gExportLookup = lookup;
}
// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr,cppcoreguidelines-pro-type-vararg,modernize-use-std-print,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-avoid-c-arrays,bugprone-easily-swappable-parameters)
