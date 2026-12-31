#include "levels.h"
#include <cmath>

void Audio::Find(IAudioEndpointVolume*& device, ULONGLONG& found, EDataFlow flow, bool& fresh)
{
    // The default device can change (headphones), so look it up again every couple of seconds.
    fresh = false;
    ULONGLONG now = GetTickCount64();
    if (device && now - found < 2000) return;
    found = now;

    IMMDeviceEnumerator* devices = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&devices)))) return;
    IMMDevice* current = nullptr;
    IAudioEndpointVolume* control = nullptr;
    if (SUCCEEDED(devices->GetDefaultAudioEndpoint(flow, eConsole, &current)))
    {
        current->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, (void**)&control);
        current->Release();
    }
    devices->Release();

    fresh = !device;
    if (device) device->Release();
    device = control;
}

bool Audio::SpeakerChanged()
{
    bool fresh;
    Find(speaker, speakerFound, eRender, fresh);
    float level = 0;
    BOOL mute = FALSE;
    if (!speaker || FAILED(speaker->GetMasterVolumeLevelScalar(&level)) || FAILED(speaker->GetMute(&mute))) return false;
    int percent = (int)std::lround(level * 100);
    bool changed = volume >= 0 && !fresh && (percent != volume || (mute != FALSE) != muted);
    volume = percent;
    muted = mute != FALSE;
    return changed;
}

bool Audio::MicrophoneChanged()
{
    bool fresh;
    Find(microphone, microphoneFound, eCapture, fresh);
    float level = 0;
    BOOL mute = FALSE;
    if (!microphone || FAILED(microphone->GetMute(&mute))) return false;
    if (SUCCEEDED(microphone->GetMasterVolumeLevelScalar(&level))) micVolume = (int)std::lround(level * 100);
    // Only muting is announced: apps move the microphone's level on their own.
    int now = mute != FALSE ? 1 : 0;
    bool changed = micMute >= 0 && !fresh && now != micMute;
    micMute = now;
    micMuted = now == 1;
    return changed;
}

bool KeyboardLight::Changed()
{
    if (!driver)
        driver = CreateFileW(L"\\\\.\\ATKACPI", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, 0, nullptr);
    if (driver == INVALID_HANDLE_VALUE) return false;

    // "DSTS" asks for a device's state; 0x00050021 is the keyboard backlight.
    DWORD request[4] = { 0x53545344, 8, 0x00050021, 0 }, answer[4] = {}, got = 0;
    if (!DeviceIoControl(driver, 0x0022240C, request, sizeof request, answer, sizeof answer, &got, nullptr)) return false;
    if (!(answer[0] & 0x10000)) return false; // this laptop has no backlight
    int now = (answer[0] & 0xFFFF) == 0x8000 ? 0 : std::min<int>(answer[0] & 0x7F, Steps);

    bool changed = level >= 0 && now != level;
    level = now;
    return changed;
}

namespace {
    std::vector<HWND> hidden;

    // The ASUS popup runs as administrator and is out of reach from here; the helper in
    // helper\ hides it while this signal is set.
    HANDLE HelperSignal()
    {
        static HANDLE signal = CreateEventW(nullptr, TRUE, FALSE, L"Local\\Kento.HidePopup");
        return signal;
    }

    // Clipping a window to nothing hides it without closing it or changing its state.
    void Clip(HWND window)
    {
        if (std::find(hidden.begin(), hidden.end(), window) != hidden.end()) return;
        HRGN nothing = CreateRectRgn(0, 0, 0, 0);
        if (SetWindowRgn(window, nothing, TRUE)) hidden.push_back(window);
        else DeleteObject(nothing);
    }
}

void SystemPopup::Hide()
{
    // Windows 11 draws its volume and brightness popup in a small untitled window of Explorer's.
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"XamlExplorerHostIslandWindow", nullptr)) != nullptr;)
    {
        RECT place;
        if (GetWindowTextLengthW(w) > 0 || !GetWindowRect(w, &place)) continue;
        int width = place.right - place.left, height = place.bottom - place.top;
        float scale = ScaleAt(place); // the popup's screen, which need not be the bar's
        if (width > 0 && width <= 420 * scale && height > 0 && height <= 200 * scale) Clip(w);
    }
    SetEvent(HelperSignal()); // ASUS laptops have a popup of their own
}

void SystemPopup::Prepare() { HelperSignal(); }

void SystemPopup::Restore()
{
    ResetEvent(HelperSignal());
    for (HWND window : hidden)
        if (IsWindow(window)) SetWindowRgn(window, nullptr, TRUE);
    hidden.clear();
}
