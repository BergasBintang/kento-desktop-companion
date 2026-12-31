// Kento: a small native status bar docked to the top of the primary screen.
#include "widgets.h"
#include "island.h"
#include "startup.h"
#include "update.h"
#include <ole2.h>
#include <cmath>

namespace {
    const int LogicalHeight = 40;
    const UINT TrayMessage = WM_APP + 1;
    const wchar_t* const AppName = L"Kento";
    enum { MenuStartup = 1, MenuExit, MenuFace }; // MenuFace + n picks face n

    class Bar
    {
    public:
        void Create()
        {
            appBarMessage = RegisterWindowMessageW(L"Kento.AppBar");
            taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

            WNDCLASSEXW kind = { sizeof kind };
            kind.lpfnWndProc = Proc;
            kind.hInstance = GetModuleHandleW(nullptr);
            kind.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            kind.lpszClassName = L"Kento.Bar";
            RegisterClassExW(&kind);
            // Tool window: hidden from Alt+Tab. No-activate: clicking it keeps focus where it was.
            CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kind.lpszClassName, AppName,
                            WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, kind.hInstance, this);

            Register();
            island.Create(window);
            Dock();
            AddTray();
            Refresh();
            ShowWindow(window, SW_SHOWNOACTIVATE);
            SetTimer(window, 1, 1000, nullptr);
        }

    private:
        HWND window = nullptr;
        UINT appBarMessage = 0, taskbarCreated = 0;
        float scale = 1;
        SystemStats stats;
        Island island;
        std::wstring date, time, key;
        std::vector<Segment> segments;

        APPBARDATA AppBar() const
        {
            APPBARDATA data = { sizeof data };
            data.hWnd = window;
            return data;
        }

        void Register()
        {
            APPBARDATA data = AppBar();
            data.uCallbackMessage = appBarMessage;
            SHAppBarMessage(ABM_NEW, &data);
        }

        // Ask Windows to reserve a strip at the top so maximized windows sit below it.
        void Dock()
        {
            // The bar is on the primary screen, whose scale may differ from the others'.
            scale = ScaleAt(MonitorFromPoint(POINT{}, MONITOR_DEFAULTTOPRIMARY));
            int height = (int)std::lround(LogicalHeight * scale);

            APPBARDATA data = AppBar();
            data.uEdge = ABE_TOP;
            data.rc = { 0, 0, GetSystemMetrics(SM_CXSCREEN), height };
            SHAppBarMessage(ABM_QUERYPOS, &data);
            data.rc.bottom = data.rc.top + height;
            SHAppBarMessage(ABM_SETPOS, &data);
            SetWindowPos(window, nullptr, data.rc.left, data.rc.top, data.rc.right - data.rc.left, height,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            island.Place(data.rc, scale);
            InvalidateRect(window, nullptr, FALSE);
        }

        void Refresh()
        {
            static const wchar_t* const Days[] = { L"Sun", L"Mon", L"Tue", L"Wed", L"Thu", L"Fri", L"Sat" };
            static const wchar_t* const Months[] = { L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                                     L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec" };
            SYSTEMTIME now;
            GetLocalTime(&now);
            wchar_t day[32], clock[16];
            swprintf_s(day, L"%s %d %s", Days[now.wDayOfWeek], now.wDay, Months[now.wMonth - 1]);
            swprintf_s(clock, L"%02d.%02d", now.wHour, now.wMinute);

            std::vector<Segment> latest = stats.Read();
            std::wstring combined = std::wstring(day) + clock;
            for (const Segment& s : latest) combined += s.icon + s.text + s.detail;
            if (combined == key) return;
            key = combined;
            date = day;
            time = clock;
            segments = latest;
            InvalidateRect(window, nullptr, FALSE);
            island.Update(latest);
        }

        // ---- Drawing ----

        float Measure(Graphics& g, const Font& font, const std::wstring& text)
        {
            RectF measured;
            g.MeasureString(text.c_str(), -1, &font, RectF(0, 0, 4000, 200), StringFormat::GenericTypographic(), &measured);
            return std::ceil(measured.Width);
        }

        void Write(Graphics& g, const Font& font, const std::wstring& text, int x, int width, int height)
        {
            SolidBrush brush(Palette::Cream);
            StringFormat format(StringFormat::GenericTypographic());
            format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsNoWrap);
            format.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(text.c_str(), -1, &font, RectF((float)x, 0, width + 4.0f, (float)height), &format, &brush);
        }

        void Paint(Graphics& g, int width, int height)
        {
            g.Clear(Palette::Body);
            g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
            Font font(Draw::Family(false), 12.5f * scale, FontStyleRegular, UnitPixel);
            int iconGap = (int)(7 * scale), groupGap = (int)(14 * scale);
            int meterWidth = (int)(28 * scale), meterHeight = (int)(3 * scale);
            int iconWidth = (int)(Draw::IconSize * scale);

            // Thin line along the bottom edge.
            SolidBrush line(Palette::Edge);
            g.FillRectangle(&line, 0, height - 1, width, 1);

            // Date and time on the left, each with its icon.
            int left = (int)(16 * scale);
            const Segment marks[] = { { L'\uE787', date }, { L'\uE823', time } };
            for (const Segment& mark : marks)
            {
                Draw::Icon(g, mark, (float)left, height / 2.0f, scale, Palette::Cream);
                left += iconWidth + iconGap;
                int textWidth = (int)Measure(g, font, mark.text);
                Write(g, font, mark.text, left, textWidth, height);
                left += textWidth + groupGap;
            }

            // Status groups, placed from the right edge inwards: icon, gauge, value.
            int x = width - (int)(16 * scale);
            for (auto s = segments.rbegin(); s != segments.rend(); ++s)
            {
                int textWidth = (int)Measure(g, font, s->text);
                // Percentages get a slot wide enough for "100%", so nothing moves when they change.
                x -= s->level >= 0 ? (int)Measure(g, font, L"100%") : textWidth;
                Write(g, font, s->text, x, textWidth, height);
                if (s->level >= 0)
                {
                    x -= iconGap + meterWidth;
                    Draw::Gauge(g, (float)x, (float)((height - meterHeight) / 2), (float)meterWidth, (float)meterHeight, s->level);
                }
                x -= iconGap + iconWidth;
                Draw::Icon(g, *s, (float)x, height / 2.0f, scale, Palette::Cream);
                x -= groupGap;
            }
        }

        // Drawn off screen first, so nothing flickers.
        void OnPaint()
        {
            PAINTSTRUCT paint;
            HDC screen = BeginPaint(window, &paint);
            RECT area;
            GetClientRect(window, &area);
            HDC memory = CreateCompatibleDC(screen);
            HBITMAP picture = CreateCompatibleBitmap(screen, area.right, area.bottom);
            HGDIOBJ previous = SelectObject(memory, picture);
            {
                Graphics g(memory);
                Paint(g, area.right, area.bottom);
            }
            BitBlt(screen, 0, 0, area.right, area.bottom, memory, 0, 0, SRCCOPY);
            SelectObject(memory, previous);
            DeleteObject(picture);
            DeleteDC(memory);
            EndPaint(window, &paint);
        }

        // ---- Tray ----

        NOTIFYICONDATAW Tray() const
        {
            NOTIFYICONDATAW data = { sizeof data };
            data.hWnd = window;
            data.uID = 1;
            return data;
        }

        void AddTray()
        {
            NOTIFYICONDATAW data = Tray();
            data.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
            data.uCallbackMessage = TrayMessage;
            data.hIcon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
                                        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
            wcscpy_s(data.szTip, AppName);
            Shell_NotifyIconW(NIM_ADD, &data);
        }

        void ShowMenu()
        {
            HMENU faces = CreatePopupMenu();
            for (int i = 0; i < Faces::Count; i++)
                AppendMenuW(faces, MF_STRING | ((int)Faces::Current() == i ? MF_CHECKED : 0), MenuFace + i, Faces::Names[i]);
            HMENU menu = CreatePopupMenu();
            bool startup = Startup::Enabled();
            AppendMenuW(menu, MF_STRING | (startup ? MF_CHECKED : 0), MenuStartup, L"Start with Windows");
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)faces, L"Face");
            AppendMenuW(menu, MF_STRING, MenuExit, L"Exit");

            POINT at;
            GetCursorPos(&at);
            SetForegroundWindow(window); // so the menu closes when you click elsewhere
            int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, window, nullptr);
            DestroyMenu(menu); // takes the face submenu with it

            if (chosen == MenuStartup) Startup::Set(!startup);
            else if (chosen == MenuExit) DestroyWindow(window);
            else if (chosen >= MenuFace && chosen < MenuFace + Faces::Count)
            {
                Faces::Choose((Face)(chosen - MenuFace));
                island.Redraw();
            }
        }

        // ---- Messages ----

        static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
        {
            if (message == WM_NCCREATE)
            {
                Bar* bar = (Bar*)((CREATESTRUCTW*)lParam)->lpCreateParams;
                bar->window = window;
                SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)bar);
            }
            Bar* bar = (Bar*)GetWindowLongPtrW(window, GWLP_USERDATA);
            return bar ? bar->Handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
        }

        LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam)
        {
            if (message == appBarMessage)
            {
                // Get out of the way of full-screen video and games.
                if (wParam == ABN_FULLSCREENAPP)
                {
                    bool onTop = lParam == 0;
                    SetWindowPos(window, onTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                    island.SetOnTop(onTop);
                }
                else if (wParam == ABN_POSCHANGED) Dock();
                return 0;
            }
            if (message == taskbarCreated) // Explorer restarted
            {
                Register();
                Dock();
                AddTray();
                return 0;
            }
            switch (message)
            {
            case WM_TIMER: Refresh(); return 0;
            case WM_PAINT: OnPaint(); return 0;
            case WM_ERASEBKGND: return 1;
            case WM_DISPLAYCHANGE:
            case WM_DPICHANGED: Dock(); return 0;
            case TrayMessage:
                if (LOWORD(lParam) == WM_RBUTTONUP) ShowMenu();
                return 0;
            case WM_DESTROY:
            {
                island.Close();
                Widgets::Stop();
                APPBARDATA data = AppBar();
                SHAppBarMessage(ABM_REMOVE, &data);
                NOTIFYICONDATAW tray = Tray();
                Shell_NotifyIconW(NIM_DELETE, &tray);
                PostQuitMessage(0);
                return 0;
            }
            }
            return DefWindowProcW(window, message, wParam, lParam);
        }
    };

    // Files an update set aside, which could not be deleted while they were in use, and new ones that
    // never got their place because the update was cut off.
    void RemoveReplaced()
    {
        std::wstring root = ProgramPath();
        root = root.substr(0, root.find_last_of(L'\\'));
        root = root.substr(0, root.find_last_of(L'\\'));
        for (const wchar_t* name : { L"bin\\Kento.exe", L"bin\\KentoHelper.exe", L"helper\\install.ps1", L"helper\\uninstall.ps1",
                                     L"README.md", L"LICENSE", L"THIRD-PARTY-NOTICES.txt", L"fonts\\OFL.txt" })
            for (const wchar_t* ending : { L".old", L".new" }) DeleteFileW((root + L"\\" + name + ending).c_str());
    }

    // True only for the "run as administrator" half of a split account, so this cannot loop
    // on machines where everything is elevated.
    bool RunningElevated()
    {
        HANDLE token;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
        TOKEN_ELEVATION_TYPE kind = TokenElevationTypeDefault;
        DWORD size = 0;
        bool known = GetTokenInformation(token, TokenElevationType, &kind, sizeof kind, &size) != FALSE;
        CloseHandle(token);
        return known && kind == TokenElevationTypeFull;
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR arguments, int)
{
    // Settings saved under the old name (TopBar) come along. Does nothing once moved.
    std::wstring data = DataFolder();
    MoveFileW((data.substr(0, data.find_last_of(L'\\')) + L"\\TopBar").c_str(), data.c_str());

    // Started by the previous version after an update: let it leave first.
    bool updated = wcsncmp(arguments, L"--updated ", 10) == 0;
    if (updated)
    {
        HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, wcstoul(arguments + 10, nullptr, 10));
        if (old)
        {
            WaitForSingleObject(old, 30000);
            CloseHandle(old);
        }
    }
    if (wcsncmp(arguments, L"--claude", 8) == 0)
    {
        // Run by a Claude Code hook: leave a note and leave. Never get in Claude's way.
        ClaudeWatch::WriteFromHook();
        return 0;
    }
    // Run by Windows with permission, to add New > Kento Folder.
    if (wcsncmp(arguments, L"--register-menu", 15) == 0) { Folders::RegisterMenu(); return 0; }
    // Opening a folder file: the Kento already running shows it.
    if (wcsncmp(arguments, L"--open-folder", 13) == 0)
    {
        std::wstring file = Trim(arguments + 13);
        if (file.size() > 1 && file.front() == L'"') file = file.substr(1, file.size() - 2);
        if (Folders::Forward(file)) return 0;
    }
    // Windows will not let files be dragged from a normal window onto an admin one. If something
    // started us as admin, ask Explorer to start a normal copy instead.
    if (RunningElevated())
    {
        std::wstring quoted = L"\"" + ProgramPath() + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", quoted.c_str(), nullptr, SW_SHOWNORMAL);
        return 0;
    }

    CreateMutexW(nullptr, TRUE, L"Kento.SingleInstance"); // released when the program ends
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    // Each screen at its own scale: drawn sharp, not stretched by Windows.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(OleInitialize(nullptr))) return 1;
    Startup::Upgrade();
    GdiplusStartupInput startup;
    ULONG_PTR gdiplus = 0;
    GdiplusStartup(&gdiplus, &startup, nullptr);
    Draw::LoadFonts();
    srand((unsigned)GetTickCount64());

    // Lives until the program ends; Windows releases everything then.
    Bar* bar = new Bar();
    bar->Create();
    Folders::Start();
    Widgets::Start();
    RemoveReplaced();
    Update::Start();
    if (updated && wcsstr(arguments, L" helper"))
        MessageBoxW(nullptr, L"The popup helper changed in this version. Run helper\\install.ps1 again to update it.", AppName,
                    MB_OK | MB_ICONINFORMATION);

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
