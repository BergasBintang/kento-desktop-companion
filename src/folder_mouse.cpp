// Clicks and drags on the Desktop. One click on a folder opens it, and holding something over
// a folder springs it open. Finding the icon under the pointer follows Prysm Folder (MIT).
#include "folders_internal.h"
#include <commctrl.h>
#include <exdisp.h>
#include <shlwapi.h>

HWND Folders::DesktopList()
{
    for (const wchar_t* kind : { L"Progman", L"WorkerW" })
        for (HWND top = nullptr; (top = FindWindowExW(nullptr, top, kind, nullptr)) != nullptr;)
        {
            HWND view = FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr);
            if (view) return FindWindowExW(view, nullptr, L"SysListView32", nullptr);
        }
    return nullptr;
}

// The Desktop's own view of its icons, to ask which file each one is.
IFolderView* Folders::DesktopView()
{
    IShellWindows* windows = nullptr;
    IDispatch* found = nullptr;
    IServiceProvider* services = nullptr;
    IShellBrowser* browser = nullptr;
    IShellView* view = nullptr;
    IFolderView* result = nullptr;
    VARIANT desktop = {}, none = {};
    desktop.vt = VT_I4;
    desktop.lVal = CSIDL_DESKTOP;
    long handle = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellWindows, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&windows))) &&
        windows->FindWindowSW(&desktop, &none, SWC_DESKTOP, &handle, SWFO_NEEDDISPATCH, &found) == S_OK &&
        SUCCEEDED(found->QueryInterface(IID_PPV_ARGS(&services))) &&
        SUCCEEDED(services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&browser))) &&
        SUCCEEDED(browser->QueryActiveShellView(&view)))
        view->QueryInterface(IID_PPV_ARGS(&result));
    if (view) view->Release();
    if (browser) browser->Release();
    if (services) services->Release();
    if (found) found->Release();
    if (windows) windows->Release();
    return result;
}

namespace {
    const DWORD SpringMs = 450;
    const UINT_PTR DragTimer = 2;

    HWND controller = nullptr;
    HWND overlay = nullptr;
    std::wstring overlayId;

    // A small buffer inside Explorer: the icon list only answers into its own memory.
    HWND list = nullptr;
    HANDLE process = nullptr;
    BYTE* remote = nullptr;

    bool pressedDown = false, dragging = false, internal = false, onDesktop = false;
    POINT pressedAt = {};
    std::wstring pressedFile, candidate;
    DWORD since = 0, outside = 0;

    std::wstring ClassOf(HWND window)
    {
        wchar_t name[64] = L"";
        GetClassNameW(window, name, 64);
        return name;
    }

    bool IsDesktopList(HWND window)
    {
        if (!window || ClassOf(window) != L"SysListView32") return false;
        HWND view = GetParent(window);
        if (!view || ClassOf(view) != L"SHELLDLL_DefView") return false;
        std::wstring top = ClassOf(GetParent(view));
        return top == L"Progman" || top == L"WorkerW";
    }

    bool Attach(HWND window)
    {
        if (window == list && remote) return true;
        if (process) CloseHandle(process);
        list = window;
        process = nullptr;
        remote = nullptr;
        DWORD id = 0;
        GetWindowThreadProcessId(window, &id);
        process = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, id);
        if (process) remote = (BYTE*)VirtualAllocEx(process, nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        return remote != nullptr;
    }

    bool Ask(UINT message, WPARAM wParam, LPARAM lParam, DWORD_PTR& answer)
    {
        return SendMessageTimeoutW(list, message, wParam, lParam, SMTO_ABORTIFHUNG, 200, &answer) != 0;
    }

    // The folder file behind icon number 'index', or empty. Names alone will not do: a shortcut
    // called Work looks just like a folder called Work.
    std::wstring FolderFile(IFolderView* view, int index)
    {
        std::wstring file;
        IShellFolder* folder = nullptr;
        PITEMID_CHILD item = nullptr;
        if (view && SUCCEEDED(view->GetFolder(IID_PPV_ARGS(&folder))) && SUCCEEDED(view->Item(index, &item)))
        {
            STRRET name = {};
            wchar_t path[MAX_PATH] = L"";
            if (SUCCEEDED(folder->GetDisplayNameOf(item, SHGDN_FORPARSING, &name)) &&
                SUCCEEDED(StrRetToBufW(&name, item, path, MAX_PATH))) file = path;
        }
        CoTaskMemFree(item);
        if (folder) folder->Release();
        size_t length = file.size();
        return length > 8 && _wcsicmp(file.c_str() + length - 8, L".kfolder") == 0 ? file : L"";
    }

    bool Bounds(int index, RECT& rect)
    {
        RECT wanted = { LVIR_BOUNDS, 0, 0, 0 };
        DWORD_PTR ok = 0;
        if (!WriteProcessMemory(process, remote + 64, &wanted, sizeof wanted, nullptr) ||
            !Ask(LVM_GETITEMRECT, index, (LPARAM)(remote + 64), ok) || !ok ||
            !ReadProcessMemory(process, remote + 64, &rect, sizeof rect, nullptr)) return false;
        MapWindowPoints(list, nullptr, (POINT*)&rect, 2);
        return true;
    }

    // The Desktop icon under a screen point: the folder it is (empty for anything else) and where.
    bool IconAt(POINT at, std::wstring& file, RECT& rect)
    {
        HWND window = WindowFromPoint(at);
        if (!IsDesktopList(window) || !Attach(window)) return false;
        LVHITTESTINFO hit = {};
        hit.pt = at;
        ScreenToClient(window, &hit.pt);
        DWORD_PTR index = 0;
        if (!WriteProcessMemory(process, remote, &hit, sizeof hit, nullptr)) { list = nullptr; return false; }
        if (!Ask(LVM_HITTEST, 0, (LPARAM)remote, index) || (int)index < 0) return false;
        ReadProcessMemory(process, remote, &hit, sizeof hit, nullptr);
        if (!(hit.flags & LVHT_ONITEM)) return false;
        IFolderView* view = Folders::DesktopView();
        file = FolderFile(view, (int)index);
        if (view) view->Release();
        return Bounds((int)index, rect);
    }

    bool FolderAt(POINT at, std::wstring& file, RECT& rect) { return IconAt(at, file, rect) && !file.empty(); }

    // A nearly invisible window over a folder's icon, so something can be dropped straight on it.
    void ShowOverlay(const RECT& rect, const std::wstring& id)
    {
        if (!overlay)
        {
            WNDCLASSW kind = {};
            kind.lpfnWndProc = DefWindowProcW;
            kind.hInstance = GetModuleHandleW(nullptr);
            kind.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
            kind.lpszClassName = L"Kento.FolderDrop";
            RegisterClassW(&kind);
            overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                                      kind.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, kind.hInstance, nullptr);
            SetLayeredWindowAttributes(overlay, 0, 36, LWA_ALPHA);
            RegisterDragDrop(overlay, Folders::NewDropTarget(overlay, false));
        }
        overlayId = id;
        SetWindowPos(overlay, HWND_TOPMOST, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }

    void HideOverlay()
    {
        if (overlay && IsWindowVisible(overlay)) ShowWindow(overlay, SW_HIDE);
    }

    void EndDrag()
    {
        KillTimer(controller, DragTimer);
        candidate.clear();
        outside = 0;
        // Left up for a moment: the drop is delivered after the button comes up.
        SetTimer(controller, 3, 300, [](HWND window, UINT, UINT_PTR timer, DWORD) { KillTimer(window, timer); HideOverlay(); });
        Folders::DragEnded();
    }

    LRESULT CALLBACK Hook(int code, WPARAM wParam, LPARAM lParam)
    {
        if (code == HC_ACTION && (wParam == WM_LBUTTONDOWN || wParam == WM_LBUTTONUP || wParam == WM_RBUTTONDOWN ||
                                  (wParam == WM_MOUSEMOVE && (GetAsyncKeyState(VK_LBUTTON) < 0))))
        {
            const MSLLHOOKSTRUCT* mouse = (const MSLLHOOKSTRUCT*)lParam;
            PostMessageW(controller, Folders::MouseMessage, wParam, MAKELPARAM(mouse->pt.x, mouse->pt.y));
        }
        return CallNextHookEx(nullptr, code, wParam, lParam);
    }

    // On a thread of its own, so a busy Kento never makes the mouse stutter.
    DWORD WINAPI Listen(void*)
    {
        SetWindowsHookExW(WH_MOUSE_LL, Hook, GetModuleHandleW(nullptr), 0);
        MSG message;
        while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
        return 0;
    }
}

void Folders::WatchMouse(HWND window)
{
    controller = window;
    CloseHandle(CreateThread(nullptr, 0, Listen, nullptr, 0, nullptr));
}

void Folders::SetOverlayFolder(const std::wstring& id) { overlayId = id; }
std::wstring Folders::OverlayFolder() { return overlayId; }

void Folders::InternalDrag(bool active)
{
    internal = active;
    dragging = active;
    if (active) SetTimer(controller, DragTimer, 40, nullptr);
    else { pressedDown = false; EndDrag(); }
}

bool Folders::ItemRect(const std::wstring& file, RECT& rect)
{
    HWND window = Folders::DesktopList();
    DWORD_PTR count = 0;
    if (!window || !Attach(window) || !Ask(LVM_GETITEMCOUNT, 0, 0, count)) return false;
    IFolderView* view = Folders::DesktopView();
    bool found = false;
    for (int i = 0; view && !found && i < (int)count; i++)
        if (_wcsicmp(FolderFile(view, i).c_str(), file.c_str()) == 0) found = Bounds(i, rect);
    if (view) view->Release();
    return found;
}

void Folders::Mouse(UINT message, POINT at)
{
    std::wstring file;
    RECT rect = {};
    if (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN)
    {
        // Pressing anywhere else closes the open folder, as on a phone.
        RECT popup = PopupRect();
        if (IsOpen() && !PopupBusy() && !PtInRect(&popup, at) && !(FolderAt(at, file, rect) && IsOpen(file))) Close();
        if (message != WM_LBUTTONDOWN) return;

        onDesktop = IconAt(at, pressedFile, rect);
        if (!onDesktop) pressedFile.clear();
        pressedDown = true;
        dragging = false;
        pressedAt = at;
    }
    else if (message == WM_MOUSEMOVE)
    {
        if (!pressedDown || dragging || !onDesktop) return;
        if (abs(at.x - pressedAt.x) <= GetSystemMetrics(SM_CXDRAG) && abs(at.y - pressedAt.y) <= GetSystemMetrics(SM_CYDRAG)) return;
        dragging = true;
        // Moving a folder's own icon is just moving it.
        if (pressedFile.empty()) SetTimer(controller, DragTimer, 40, nullptr);
    }
    else
    {
        bool click = pressedDown && !dragging && !pressedFile.empty() && GetKeyState(VK_CONTROL) >= 0 &&
                     GetKeyState(VK_SHIFT) >= 0;
        if (pressedDown && dragging) EndDrag();
        pressedDown = dragging = false;
        if (click && !IsOpen(pressedFile) && FolderAt(at, file, rect) && _wcsicmp(file.c_str(), pressedFile.c_str()) == 0)
        {
            Scan();
            Open(file, rect, false);
        }
    }
}

void Folders::DragTick()
{
    // The release can be missed while Explorer is busy with its own drag.
    if (!internal && GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) >= 0)
    {
        pressedDown = dragging = false;
        EndDrag();
        return;
    }
    POINT at = {};
    GetCursorPos(&at);
    RECT popup = PopupRect(), over = {};
    if (overlay && IsWindowVisible(overlay)) GetWindowRect(overlay, &over);

    if (IsOpen() && PtInRect(&popup, at)) { outside = 0; candidate.clear(); HideOverlay(); return; }

    std::wstring file;
    RECT rect = {};
    if (PtInRect(&over, at)) { file = candidate; rect = over; }
    else
    {
        HideOverlay();
        if (!FolderAt(at, file, rect)) file.clear();
    }

    if (file.empty())
    {
        candidate.clear();
        if (IsOpen() && !PopupBusy())
        {
            if (!outside) outside = GetTickCount();
            else if (GetTickCount() - outside > 700) { Close(); outside = 0; }
        }
        return;
    }
    outside = 0;
    if (file != candidate)
    {
        candidate = file;
        since = GetTickCount();
        ShowOverlay(rect, IdOf(file));
        return;
    }
    if (!IsOpen(file) && GetTickCount() - since >= SpringMs) Open(file, rect, true);
}
