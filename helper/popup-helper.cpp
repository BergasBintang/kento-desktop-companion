// Kento Popup Helper: hides the ASUS popup while Kento's island is showing the same thing.
//
// ASUS's popup runs as administrator, so only an administrator program can touch its window. This one
// runs with those rights, so it is kept as small as possible: it reads nothing, writes nothing and
// listens to nothing but one yes/no signal from Kento. Install it with helper\install.ps1.
#include <windows.h>

namespace {
    const wchar_t* const Signal = L"Local\\Kento.HidePopup";    // made and set by Kento
    const wchar_t* const Kento = L"Kento.SingleInstance";      // exists while Kento runs

    void ClipAll(bool hide)
    {
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"CNewOsd", nullptr)) != nullptr;)
        {
            HRGN nothing = hide ? CreateRectRgn(0, 0, 0, 0) : nullptr;
            if (!SetWindowRgn(w, nothing, TRUE) && nothing) DeleteObject(nothing);
        }
    }

    bool KentoRunning()
    {
        HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, Kento);
        if (mutex) CloseHandle(mutex);
        return mutex != nullptr;
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
    CreateMutexW(nullptr, TRUE, L"Local\\Kento.PopupHelper");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    HANDLE signal = nullptr;
    for (;;)
    {
        if (!signal) signal = OpenEventW(SYNCHRONIZE, FALSE, Signal);
        if (!signal) { Sleep(1000); continue; } // Kento has not started yet
        if (WaitForSingleObject(signal, INFINITE) != WAIT_OBJECT_0) return 1;

        // Never for longer than this, in case Kento stops without taking the signal back.
        ULONGLONG until = GetTickCount64() + 15000;
        while (WaitForSingleObject(signal, 0) == WAIT_OBJECT_0 && GetTickCount64() < until && KentoRunning())
        {
            ClipAll(true);
            Sleep(15);
        }
        ClipAll(false);

        // Still set after that means Kento is gone or stuck: let go and wait for a fresh one.
        if (WaitForSingleObject(signal, 0) == WAIT_OBJECT_0)
        {
            CloseHandle(signal);
            signal = nullptr;
            Sleep(1000);
        }
    }
}
