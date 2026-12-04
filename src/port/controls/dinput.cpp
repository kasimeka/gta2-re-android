// DirectInput 7 keyboard (and an idle mouse device) for the game.
//
// The controls slice applies key events (keyboard.h) with DirectInput scan codes
// for touch, keyboard and gamepad input on the game's thread; devices expose both
// immediate state (GetDeviceState) and the buffered event queue (GetDeviceData)
// the game uses. The game opens a mouse too, but Android never feeds it.
#include <cstring>
#include <cstddef>
#include <cstdint>
#include <windows.h>
#include <dinput.h>
#include <algorithm>
#include <array>
#include <utility>

#include "common/fixed_ring.h"
#include "common/log.h"
#include "common/port_api.h"
#include "controls/keyboard.h"

extern "C" {
const GUID GUID_XAxis = {0xA36D02E0, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_YAxis = {0xA36D02E1, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_ZAxis = {0xA36D02E2, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_RxAxis = {0xA36D02F4, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_RyAxis = {0xA36D02F5, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_RzAxis = {0xA36D02E3, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_Slider = {0xA36D02E4, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_Button = {0xA36D02F0, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_Key = {0x55728220, 0xD33C, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_POV = {0xA36D02F2, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_Unknown = {0xA36D02F3, 0xC9F3, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_SysMouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID GUID_Joystick = {0x6F1D2B70, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID IID_IDirectInputDevice2A = {0x5944E682, 0xC92E, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID gta2_diprop_guids[8] = {};
}

namespace
{
auto SameGuid(const GUID& a, const GUID& b) -> bool
{
    return memcmp(&a, &b, sizeof(GUID)) == 0;
}

constexpr size_t kNumScanCodes = 256;
// Buffered key events, at most. The menus never read them, so the buffer fills there; like DirectInput's own
// buffer it then keeps the oldest events and reports DI_BUFFEROVERFLOW on the next read.
constexpr size_t kMaxKeyEvents = 256;
constexpr BYTE kKeyDown = 0x80;

// All key state belongs to the game's thread.
std::array<BYTE, kNumScanCodes> gKeys{};
// Keys pressed since the last state read: a tap shorter than one game frame
// still reads as down once (the game polls key state once per frame).
std::array<BYTE, kNumScanCodes> gLatched{};
FixedRing<DIDEVICEOBJECTDATA, kMaxKeyEvents> gKeyEvents;
bool gKeyEventsOverflowed = false;
DWORD gSequence = 0;

void PushKeyEvent(Keyboard::Dik dik, BYTE state)
{
    const DIDEVICEOBJECTDATA entry = {dik.code, state, static_cast<DWORD>(gta2_port_now_ms()), ++gSequence};
    if (!gKeyEvents.TryPush(entry) && !gKeyEventsOverflowed)
    {
        gKeyEventsOverflowed = true;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): the Android log is printf-style
        PortLog::Print(PortLog::Level::Info, "GTA2_INPUT",
                       "keyboard event buffer full (kMaxKeyEvents = %zu): newer events dropped until the game reads it",
                       kMaxKeyEvents);
    }
}

enum class Kind : uint8_t
{
    Keyboard,
    Mouse
};

class PortDevice final : public IDirectInputDevice2A
{
  public:
    explicit PortDevice(Kind k) : mKind(k)
    {
    }

    // The game asks a device only for IID_IDirectInputDevice2A (InputRecorder_67F8B0.cpp), which this class is.
    auto QueryInterface(REFIID, void** out) -> HRESULT override
    {
        AddRef();
        *out = this;
        return S_OK;
    }
    auto AddRef() -> ULONG override
    {
        return ++mRefs;
    }
    auto Release() -> ULONG override
    {
        const ULONG r = --mRefs;
        if (r == 0U)
        {
            delete this;
        }
        return r;
    }
    auto GetCapabilities(LPVOID /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto EnumObjects(LPVOID /*unused*/, LPVOID /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto GetProperty(REFGUID, LPDIPROPHEADER /*unused*/) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }
    auto SetProperty(REFGUID, LPCDIPROPHEADER /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto Acquire() -> HRESULT override
    {
        mAcquired = true;
        return DI_OK;
    }
    auto Unacquire() -> HRESULT override
    {
        mAcquired = false;
        return DI_OK;
    }
    auto GetDeviceState(DWORD size, LPVOID data) -> HRESULT override
    {
        if (!mAcquired)
        {
            return DIERR_NOTACQUIRED;
        }
        if (mKind == Kind::Keyboard)
        {
            std::array<BYTE, kNumScanCodes> state{};
            std::ranges::transform(gKeys, gLatched, state.begin(),
                                   [](BYTE held, BYTE latched) { return static_cast<BYTE>(held | latched); });
            gLatched.fill(0);
            memcpy(data, state.data(), std::min<size_t>(size, state.size()));
        }
        else
        {
            const DIMOUSESTATE still = {};
            memcpy(data, &still, std::min<size_t>(size, sizeof(still)));
        }
        return DI_OK;
    }
    auto GetDeviceData(DWORD objSize, LPDIDEVICEOBJECTDATA out, LPDWORD inOut, DWORD flags) -> HRESULT override
    {
        if (!mAcquired)
        {
            return DIERR_NOTACQUIRED;
        }
        if (mKind == Kind::Mouse)
        {
            *inOut = 0;
            return DI_OK;
        }
        const DWORD n = static_cast<DWORD>(std::min<size_t>(*inOut, gKeyEvents.Size()));
        if (out != nullptr)
        {
            for (DWORD i = 0; i < n; ++i)
            {
                // DirectInput's records are sized by the caller.
                // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-bounds-pointer-arithmetic)
                memcpy(reinterpret_cast<BYTE*>(out) + static_cast<size_t>(i * objSize), &gKeyEvents[i],
                       sizeof(DIDEVICEOBJECTDATA));
                // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-bounds-pointer-arithmetic)
            }
        }
        *inOut = n;
        if ((flags & DIGDD_PEEK) != 0U)
        {
            return gKeyEventsOverflowed ? DI_BUFFEROVERFLOW : DI_OK;
        }
        gKeyEvents.PopFront(n);
        const bool overflowed = std::exchange(gKeyEventsOverflowed, false);
        return overflowed ? DI_BUFFEROVERFLOW : DI_OK;
    }
    auto SetDataFormat(LPCDIDATAFORMAT /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto SetEventNotification(HANDLE /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto SetCooperativeLevel(HWND /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto GetObjectInfo(LPVOID /*unused*/, DWORD /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }
    auto GetDeviceInfo(LPDIDEVICEINSTANCEA info) -> HRESULT override
    {
        memset(info, 0, sizeof(*info));
        info->dwSize = sizeof(*info);
        info->dwDevType = mKind == Kind::Keyboard ? DIDEVTYPE_KEYBOARD : DIDEVTYPE_MOUSE;
        // NOLINTBEGIN(cppcoreguidelines-pro-bounds-array-to-pointer-decay): DirectInput's fixed C string fields
        strcpy(info->tszInstanceName, mKind == Kind::Keyboard ? "Keyboard" : "Mouse");
        strcpy(info->tszProductName, info->tszInstanceName);
        // NOLINTEND(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
        return DI_OK;
    }
    auto RunControlPanel(HWND /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto Initialize(HINSTANCE /*unused*/, DWORD /*unused*/, REFGUID) -> HRESULT override
    {
        return DI_OK;
    }
    auto CreateEffect(REFGUID, LPVOID /*unused*/, LPVOID* /*unused*/, LPUNKNOWN /*unused*/) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }
    auto EnumEffects(LPVOID /*unused*/, LPVOID /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto GetEffectInfo(LPVOID /*unused*/, REFGUID) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }
    auto GetForceFeedbackState(LPDWORD /*unused*/) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }
    auto SendForceFeedbackCommand(DWORD /*unused*/) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }
    auto EnumCreatedEffectObjects(LPVOID /*unused*/, LPVOID /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto Escape(LPVOID /*unused*/) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }
    auto Poll() -> HRESULT override
    {
        return DI_NOEFFECT;
    }
    auto SendDeviceData(DWORD /*unused*/, LPVOID /*unused*/, LPDWORD /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DIERR_UNSUPPORTED;
    }

  private:
    Kind mKind;
    ULONG mRefs = 1;
    bool mAcquired = false;
};

class PortDirectInput final : public IDirectInputA
{
  public:
    // The game never asks DirectInput itself for another interface.
    auto QueryInterface(REFIID, void** out) -> HRESULT override
    {
        *out = this;
        return S_OK;
    }
    auto AddRef() -> ULONG override
    {
        return 1;
    }
    auto Release() -> ULONG override
    {
        return 1;
    }
    auto CreateDevice(REFGUID guid, IDirectInputDeviceA** out, LPUNKNOWN /*unused*/) -> HRESULT override
    {
        if (SameGuid(guid, GUID_SysKeyboard))
        {
            *out = new PortDevice(Kind::Keyboard); // NOLINT(cppcoreguidelines-owning-memory): COM: Release deletes it
            return DI_OK;
        }
        if (SameGuid(guid, GUID_SysMouse))
        {
            *out = new PortDevice(Kind::Mouse); // NOLINT(cppcoreguidelines-owning-memory): COM: Release deletes it
            return DI_OK;
        }
        *out = nullptr;
        return DIERR_DEVICENOTREG;
    }
    auto EnumDevices(DWORD /*unused*/, LPDIENUMDEVICESCALLBACKA /*unused*/, LPVOID /*unused*/, DWORD /*unused*/)
        -> HRESULT override
    {
        return DI_OK; // no game controllers yet
    }
    auto GetDeviceStatus(REFGUID) -> HRESULT override
    {
        return DI_OK;
    }
    auto RunControlPanel(HWND /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
    auto Initialize(HINSTANCE /*unused*/, DWORD /*unused*/) -> HRESULT override
    {
        return DI_OK;
    }
};
PortDirectInput gDirectInput;
} // namespace

extern "C" {

auto DirectInputCreateA(HINSTANCE /*unused*/, DWORD /*unused*/, LPDIRECTINPUTA* out, LPUNKNOWN /*unused*/) -> HRESULT
{
    *out = &gDirectInput;
    return DI_OK;
}
} // extern "C"

namespace Keyboard
{
void Apply(const KeyEvent& event)
{
    GTA2_ASSERT(event.dik.code != 0, "key event without a scan code (vk 0x%x)", event.vk.code);
    const bool down = event.action == KeyAction::Down;
    const BYTE state = down ? kKeyDown : 0;
    BYTE& held = gKeys[event.dik.code];
    if (held != state || down)
    {
        PushKeyEvent(event.dik, state);
    }
    held = state;
    if (down)
    {
        gLatched[event.dik.code] = kKeyDown;
    }
    const LPARAM lParam = 1 | (static_cast<LPARAM>(event.dik.code) << 16) | (down ? 0 : (3U << 30));
    gta2_port_post_message(down ? WM_KEYDOWN : WM_KEYUP, event.vk.code, lParam);
    if (down && event.typed)
    {
        gta2_port_post_message(WM_CHAR, *event.typed, lParam);
    }
}

void ReleaseAll()
{
    for (size_t sc = 1; sc < kNumScanCodes; ++sc)
    {
        if (gKeys[sc] != 0U)
        {
            gKeys[sc] = 0;
            PushKeyEvent(Dik{static_cast<uint8_t>(sc)}, 0);
        }
    }
}
} // namespace Keyboard
