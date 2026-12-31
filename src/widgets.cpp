// The desktop widget: its window, moving, sizing and scrolling, and the three things it shows.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include "draw.h"
#include "football.h"
#include "space.h"
#include "tabs.h"
#include "widgets.h"
#include <iphlpapi.h>
#include <cmath>

const wchar_t* const Widgets::Names[Widgets::Count] = { L"Sticky note", L"Internet speed", L"League table", L"Results" };

namespace {
    enum Kind { Note, Speed, Table, Results };
    const float Smallest = 170, Largest = 420, Grip = 20; // in 100%-scale units
    const UINT_PTR SecondTimer = 1, ScrollTimer = 2;
    const int History = 60;

    HWND window = nullptr, editor = nullptr, owner = nullptr;
    float scale = 1;
    bool chosen[Widgets::Count] = {};
    int tableOf = 0, resultsOf = 0;     // which competition each football page shows
    int left = -1, top = -1;            // pixels; -1 until placed
    float width = Smallest, height = Smallest;
    int page = 0;
    float scroll = 0;                   // where the stack is, in pages
    int wheelSum = 0;
    ULONGLONG wheelAfter = 0;
    bool moving = false, sizing = false, hovering = false;
    POINT grabbed = {};
    RECT before = {};

    std::wstring note;
    HFONT noteFont = nullptr;
    HBRUSH noteBrush = nullptr;

    unsigned long long lastIn = 0, lastOut = 0, lastTick = 0;
    double down = 0, up = 0;            // bytes a second
    double downs[History] = {}, ups[History] = {};
    unsigned long long today = 0;       // bytes, both ways, while Kento ran
    int todayDate = 0, unsaved = 0;

    std::wstring Settings() { return DataFolder() + L"\\widgets.txt"; }
    std::wstring NoteFile() { return DataFolder() + L"\\note.txt"; }
    std::wstring UsageFile() { return DataFolder() + L"\\usage.txt"; }

    std::vector<int> Stack()
    {
        std::vector<int> stack;
        for (int i = 0; i < Widgets::Offered(); i++)
            if (chosen[i]) stack.push_back(i);
        return stack;
    }

    void Save()
    {
        EnsureDataFolder();
        // The second line was Now playing, which is on the island now.
        WriteLines(Settings(), { std::to_wstring(chosen[Note]), L"0", std::to_wstring(chosen[Speed]),
                                 std::to_wstring(left), std::to_wstring(top), std::to_wstring((int)width),
                                 std::to_wstring((int)height), std::to_wstring(page),
                                 std::to_wstring(chosen[Table]), std::to_wstring(chosen[Results]) });
    }

    void Load()
    {
        std::vector<std::wstring> lines;
        if (ReadLines(Settings(), lines) && lines.size() >= 8)
        {
            chosen[Note] = lines[0] == L"1";
            chosen[Speed] = lines[2] == L"1";
            left = _wtoi(lines[3].c_str());
            top = _wtoi(lines[4].c_str());
            width = std::max(Smallest, std::min(Largest, (float)_wtoi(lines[5].c_str())));
            height = std::max(Smallest, std::min(Largest, (float)_wtoi(lines[6].c_str())));
            page = _wtoi(lines[7].c_str());
            if (lines.size() >= 10) { chosen[Table] = lines[8] == L"1"; chosen[Results] = lines[9] == L"1"; }
        }
        if (ReadLines(NoteFile(), lines))
        {
            note.clear();
            for (size_t i = 0; i < lines.size(); i++) note += (i ? L"\r\n" : L"") + lines[i];
        }
        if (ReadLines(UsageFile(), lines) && lines.size() >= 2)
        {
            todayDate = _wtoi(lines[0].c_str());
            today = _wcstoui64(lines[1].c_str(), nullptr, 10);
        }
    }

    void SaveNote()
    {
        EnsureDataFolder();
        std::vector<std::wstring> lines;
        for (size_t start = 0; start <= note.size();)
        {
            size_t end = note.find(L"\r\n", start);
            if (end == std::wstring::npos) end = note.size();
            lines.push_back(note.substr(start, end - start));
            start = end + 2;
        }
        WriteLines(NoteFile(), lines);
    }

    void SaveUsage()
    {
        if (!todayDate) return;
        EnsureDataFolder();
        WriteLines(UsageFile(), { std::to_wstring(todayDate), std::to_wstring(today) });
        unsaved = 0;
    }

    // Bytes through the real network cards, so a VPN is not counted twice.
    void Measure()
    {
        MIB_IF_TABLE2* table = nullptr;
        if (GetIfTable2(&table) != NO_ERROR) return;
        unsigned long long in = 0, out = 0;
        for (ULONG i = 0; i < table->NumEntries; i++)
        {
            const MIB_IF_ROW2& card = table->Table[i];
            if (!card.InterfaceAndOperStatusFlags.HardwareInterface || card.OperStatus != IfOperStatusUp) continue;
            in += card.InOctets;
            out += card.OutOctets;
        }
        FreeMibTable(table);

        ULONGLONG now = GetTickCount64();
        SYSTEMTIME time;
        GetLocalTime(&time);
        int date = time.wYear * 10000 + time.wMonth * 100 + time.wDay;
        if (date != todayDate) { todayDate = date; today = 0; }
        if (lastTick && now > lastTick && in >= lastIn && out >= lastOut)
        {
            double seconds = (now - lastTick) / 1000.0;
            down = (in - lastIn) / seconds;
            up = (out - lastOut) / seconds;
            today += (in - lastIn) + (out - lastOut);
        }
        else down = up = 0; // a card came or went
        lastIn = in;
        lastOut = out;
        lastTick = now;
        std::move(downs + 1, downs + History, downs);
        std::move(ups + 1, ups + History, ups);
        downs[History - 1] = down;
        ups[History - 1] = up;
        if (++unsaved >= 30) SaveUsage();
    }

    std::wstring Amount(double bytes)
    {
        const wchar_t* units[] = { L"KB", L"MB", L"GB", L"TB" };
        int unit = 0;
        for (bytes /= 1024; bytes >= 1000 && unit < 3; unit++) bytes /= 1024;
        wchar_t text[32];
        swprintf_s(text, bytes < 10 && unit ? L"%.1f %s" : L"%.0f %s", bytes, units[unit]);
        return text;
    }

    // ---- Drawing: everything below is in pixels ----

    void Text(Graphics& g, const std::wstring& text, float size, bool bold, const RectF& area, int alpha,
              StringAlignment align, bool wrap = false, StringAlignment line = StringAlignmentCenter)
    {
        Color colour = Fade(Palette::Cream, alpha);
        if (Draw::NeedsRich(text) && Draw::Rich(g, text, size * scale, bold, area, colour, align, wrap)) return;
        Font font(Draw::Family(bold), size * scale, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brush(colour);
        StringFormat format;
        format.SetAlignment(align);
        format.SetLineAlignment(line);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        format.SetFormatFlags(wrap ? StringFormatFlagsLineLimit : StringFormatFlagsNoWrap);
        g.DrawString(text.c_str(), -1, &font, area, &format, &brush);
    }

    // The room inside a page, its title taken off.
    RectF Inside(float w, float h) { return RectF(14 * scale, 34 * scale, w - 32 * scale, h - 46 * scale); }

    void DrawNote(Graphics& g, float w, float h)
    {
        if (editor) return; // the editor lies over it
        if (note.empty()) Text(g, L"Click to write", 12, false, Inside(w, h), 110, StringAlignmentCenter);
        else Text(g, note, 12.5f, false, Inside(w, h), 235, StringAlignmentNear, true, StringAlignmentNear);
    }

    void DrawSpeed(Graphics& g, float w, float h)
    {
        RectF room = Inside(w, h);
        float u = scale;
        auto row = [&](float y, const wchar_t* label, double bytes, const Color& colour) {
            SolidBrush dot(colour);
            g.FillEllipse(&dot, room.X, y + 9 * u, 7 * u, 7 * u);
            Text(g, label, 11, false, RectF(room.X + 12 * u, y, 60 * u, 26 * u), 160, StringAlignmentNear);
            Text(g, Amount(bytes) + L"/s", 16, true, RectF(room.X + 40 * u, y, room.Width - 40 * u, 26 * u), 255,
                 StringAlignmentFar);
        };
        row(room.Y, L"Down", down, Palette::Good);
        row(room.Y + 26 * u, L"Up", up, Palette::Amber);

        RectF graph(room.X, room.Y + 58 * u, room.Width, room.Height - 76 * u);
        if (graph.Height > 8 * u)
        {
            double most = 50 * 1024; // so that a quiet line stays low
            for (int i = 0; i < History; i++) most = std::max(most, std::max(downs[i], ups[i]));
            auto line = [&](const double* values, const Color& colour) {
                PointF points[History];
                for (int i = 0; i < History; i++)
                    points[i] = PointF(graph.X + graph.Width * i / (History - 1),
                                       graph.GetBottom() - (float)(values[i] / most) * graph.Height);
                Pen pen(colour, 1.5f * u);
                pen.SetLineJoin(LineJoinRound);
                g.DrawLines(&pen, points, History);
            };
            line(ups, Palette::Amber);
            line(downs, Palette::Good);
        }
        Text(g, L"Today  " + Amount((double)today), 10.5f, false,
             RectF(room.X, room.GetBottom() - 14 * u, room.Width, 16 * u), 150, StringAlignmentNear);
    }

    // The competitions with a table that has the club in it.
    std::vector<const Football::Competition*> Tables(const Football::View& view)
    {
        std::vector<const Football::Competition*> tables;
        for (const Football::Competition& competition : view.competitions)
            for (const Football::Row& row : competition.table)
                if (row.id == view.club.id) { tables.push_back(&competition); break; }
        return tables;
    }

    // Under the title: whose page it is, and what a click switches between.
    void Heading(Graphics& g, float w, const std::wstring& club, const std::wstring& shown)
    {
        Text(g, club, 12, true, RectF(14 * scale, 29 * scale, w * 0.55f, 18 * scale), 255, StringAlignmentNear);
        Text(g, shown + L"  \u203A", 10.5f, true, RectF(w * 0.5f, 29 * scale, w * 0.5f - 16 * scale, 18 * scale), 160,
             StringAlignmentFar);
    }

    void Waiting(Graphics& g, float w, float h, const Football::View& view)
    {
        Text(g, view.club.id.empty() ? L"Choose a club on the island" : view.failed ? L"Could not reach the scores" : view.loaded ? L"Nothing to show" : L"Fetching...", 12,
             false, Inside(w, h), 110, StringAlignmentCenter);
    }

    void DrawTable(Graphics& g, float w, float h)
    {
        Football::View view = Football::Now();
        std::vector<const Football::Competition*> tables = Tables(view);
        if (tables.empty()) { Waiting(g, w, h, view); return; }
        const Football::Competition& shown = *tables[tableOf % tables.size()];
        float u = scale, room = w - 32 * u, x = 14 * u;
        Heading(g, w, view.club.name, shown.name);

        bool wide = room >= 200 * u;
        int rows = (int)shown.table.size(), fit = std::max(1, (int)((h - 76 * u) / (17 * u))), at = 0;
        for (int i = 0; i < rows; i++)
            if (shown.table[i].id == view.club.id) at = i;
        int first = std::max(0, std::min(at - fit / 2, rows - fit));

        auto cell = [&](float left, float y, float width, const std::wstring& text, bool bold, int alpha, StringAlignment align) {
            Text(g, text, 10.5f, bold, RectF(left, y, width, 17 * u), alpha, align);
        };
        float end = x + room, y = 49 * u;
        if (wide)
        {
            cell(end - 92 * u, y, 24 * u, L"P", true, 110, StringAlignmentFar);
            cell(end - 66 * u, y, 34 * u, L"GD", true, 110, StringAlignmentFar);
        }
        cell(end - 30 * u, y, 30 * u, L"Pts", true, 110, StringAlignmentFar);
        for (int i = first; i < rows && i < first + fit; i++)
        {
            const Football::Row& row = shown.table[i];
            bool ours = row.id == view.club.id;
            int shade = ours ? 255 : 170;
            y = (66 + (i - first) * 17.0f) * u;
            if (ours)
            {
                GraphicsPath path;
                Draw::RoundedPath(path, x - 4 * u, y, room + 8 * u, 17 * u, 6 * u);
                SolidBrush lit(Fade(Palette::Cream, 26));
                g.FillPath(&lit, &path);
            }
            cell(x, y, 22 * u, std::to_wstring(row.rank), ours, shade, StringAlignmentNear);
            cell(x + 22 * u, y, room - (wide ? 116 : 54) * u, row.name, ours, shade, StringAlignmentNear);
            if (wide)
            {
                cell(end - 92 * u, y, 24 * u, std::to_wstring(row.played), ours, shade, StringAlignmentFar);
                cell(end - 66 * u, y, 34 * u, (row.difference > 0 ? L"+" : L"") + std::to_wstring(row.difference), ours,
                     shade, StringAlignmentFar);
            }
            cell(end - 30 * u, y, 30 * u, std::to_wstring(row.points), ours, shade, StringAlignmentFar);
        }
    }

    // Recent matches and those to come. The first view is every competition together.
    void DrawResults(Graphics& g, float w, float h)
    {
        Football::View view = Football::Now();
        if (view.competitions.empty()) { Waiting(g, w, h, view); return; }
        int choice = resultsOf % (int)(view.competitions.size() + 1);
        std::vector<Football::Match> matches;
        for (int i = 0; i < (int)view.competitions.size(); i++)
            if (choice == 0 || choice == i + 1)
                matches.insert(matches.end(), view.competitions[i].matches.begin(), view.competitions[i].matches.end());
        std::sort(matches.begin(), matches.end(),
                  [](const Football::Match& a, const Football::Match& b) { return a.kickoff < b.kickoff; });
        float u = scale, room = w - 32 * u, x = 14 * u;
        Heading(g, w, view.club.name, choice == 0 ? L"All" : view.competitions[choice - 1].name);

        // As many as fit, mostly ones already played.
        int count = (int)matches.size(), fit = std::max(1, (int)((h - 60 * u) / (17 * u))), played = 0;
        while (played < count && matches[played].state == L"post") played++;
        int first = std::max(0, std::min(played - (fit + 1) / 2, count - fit));
        bool dated = room >= 230 * u;
        float from = x + (dated ? 46 * u : 0), side = (x + room - from - 34 * u) / 2;
        for (int i = first; i < count && i < first + fit; i++)
        {
            const Football::Match& match = matches[i];
            float y = (50 + (i - first) * 17.0f) * u;
            bool coming = match.state == L"pre";
            std::wstring day = match.when.size() > 4 ? match.when.substr(4, match.when.find(L',') - 4) : L"";
            std::wstring score = coming ? L"v" : std::to_wstring(match.homeGoals) + L" - " + std::to_wstring(match.awayGoals);
            if (dated) Text(g, day, 9.5f, false, RectF(x, y, 46 * u, 17 * u), 110, StringAlignmentNear);
            Text(g, match.home, 10.5f, false, RectF(from, y, side, 17 * u), coming ? 140 : 210, StringAlignmentFar);
            Text(g, score, 10.5f, true, RectF(from + side, y, 34 * u, 17 * u), coming ? 140 : 255, StringAlignmentCenter);
            Text(g, match.away, 10.5f, false, RectF(from + side + 34 * u, y, side, 17 * u), coming ? 140 : 210,
                 StringAlignmentNear);
        }
    }

    void Render()
    {
        if (!window) return;
        RECT place;
        GetWindowRect(window, &place);
        SIZE size = { (int)(width * scale), (int)(height * scale) };
        float w = (float)size.cx, h = (float)size.cy, u = scale;
        std::vector<int> stack = Stack();

        Bitmap bitmap(size.cx, size.cy, PixelFormat32bppPARGB);
        {
            Graphics g(&bitmap);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAlias);
            GraphicsPath body;
            Draw::SquirclePath(body, 0.5f, 0.5f, w - 1, h - 1, 30 * u);
            SolidBrush fill(Palette::Body);
            g.FillPath(&fill, &body);
            Pen edge(Palette::Edge, u);
            g.DrawPath(&edge, &body);

            g.SetClip(&body);
            for (int i = 0; i < (int)stack.size(); i++)
            {
                if (std::fabs(i - scroll) >= 1) continue;
                GraphicsState saved = g.Save();
                g.TranslateTransform(0, (i - scroll) * h);
                Text(g, Widgets::Names[stack[i]], 10.5f, true, RectF(14 * u, 10 * u, w - 28 * u, 18 * u), 130,
                     StringAlignmentNear);
                if (stack[i] == Note) DrawNote(g, w, h);
                else if (stack[i] == Speed) DrawSpeed(g, w, h);
                else if (stack[i] == Table) DrawTable(g, w, h);
                else DrawResults(g, w, h);
                g.Restore(saved);
            }
            // One dot for each page, down the right side.
            if (stack.size() > 1)
                for (int i = 0; i < (int)stack.size(); i++)
                {
                    SolidBrush dot(Fade(Palette::Cream, i == page ? 230 : 70));
                    float y = h / 2 + (i - (stack.size() - 1) / 2.0f) * 10 * u;
                    g.FillEllipse(&dot, w - 10 * u, y - 2.5f * u, 5 * u, 5 * u);
                }
            if (hovering || sizing)
            {
                Pen grip(Fade(Palette::Cream, 120), 1.5f * u);
                g.DrawLine(&grip, w - 16 * u, h - 8 * u, w - 8 * u, h - 16 * u);
                g.DrawLine(&grip, w - 11 * u, h - 8 * u, w - 8 * u, h - 11 * u);
            }
        }

        HBITMAP picture = nullptr;
        if (bitmap.GetHBITMAP(Color(0, 0, 0, 0), &picture) != Ok) return;
        HDC screen = GetDC(nullptr);
        HDC memory = CreateCompatibleDC(screen);
        HGDIOBJ previous = SelectObject(memory, picture);
        POINT position = { place.left, place.top }, origin = { 0, 0 };
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
        UpdateLayeredWindow(window, screen, &position, &size, memory, &origin, 0, &blend, ULW_ALPHA);
        SelectObject(memory, previous);
        DeleteObject(picture);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
    }

    // ---- The note editor: a Windows text box laid over the note, so typing works as usual ----

    void CloseEditor()
    {
        if (!editor) return;
        HWND closing = editor;
        editor = nullptr;
        int length = GetWindowTextLengthW(closing);
        std::wstring text(length + 1, 0);
        GetWindowTextW(closing, &text[0], length + 1);
        text.resize(length);
        note = text;
        SaveNote();
        DestroyWindow(closing);
        Render();
    }

    LRESULT CALLBACK EditorKeys(HWND box, UINT message, WPARAM wParam, LPARAM lParam)
    {
        WNDPROC usual = (WNDPROC)GetWindowLongPtrW(box, GWLP_USERDATA);
        if (message == WM_KEYDOWN && wParam == VK_ESCAPE) { PostMessageW(window, WM_APP, 0, 0); return 0; }
        if (message == WM_CHAR && wParam == VK_ESCAPE) return 0;
        if (message == WM_CHAR && wParam == 1) { SendMessageW(box, EM_SETSEL, 0, -1); return 0; } // Ctrl+A
        // A Windows text box has no Ctrl+Backspace of its own, and would type a stray character.
        if (message == WM_CHAR && wParam == 127) return 0;
        if (message == WM_KEYDOWN && wParam == VK_BACK && GetKeyState(VK_CONTROL) < 0)
        {
            DWORD from = 0, to = 0;
            SendMessageW(box, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
            if (from == to)
            {
                int length = GetWindowTextLengthW(box);
                std::wstring text(length + 1, 0);
                GetWindowTextW(box, &text[0], length + 1);
                text.resize(length);
                SendMessageW(box, EM_SETSEL, WordStart(text, to), to);
            }
            SendMessageW(box, EM_REPLACESEL, TRUE, (LPARAM)L"");
            return 0;
        }
        if (message == WM_KILLFOCUS) PostMessageW(window, WM_APP, 0, 0);
        return CallWindowProcW(usual, box, message, wParam, lParam);
    }

    void OpenEditor()
    {
        if (editor) return;
        RECT place;
        GetWindowRect(window, &place);
        RectF room = Inside(width * scale, height * scale);
        editor = CreateWindowExW(WS_EX_TOOLWINDOW, L"EDIT", note.c_str(),
                                 WS_POPUP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
                                 place.left + (int)room.X, place.top + (int)room.Y, (int)room.Width, (int)room.Height,
                                 window, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!editor) return;
        SendMessageW(editor, WM_SETFONT, (WPARAM)noteFont, FALSE);
        SendMessageW(editor, EM_SETLIMITTEXT, 4000, 0);
        SetWindowLongPtrW(editor, GWLP_USERDATA, SetWindowLongPtrW(editor, GWLP_WNDPROC, (LONG_PTR)EditorKeys));
        ShowWindow(editor, SW_SHOW);
        SetForegroundWindow(editor);
        SetFocus(editor);
        int end = GetWindowTextLengthW(editor);
        SendMessageW(editor, EM_SETSEL, end, end);
        Render();
    }

    // ---- The window ----

    void Turn(int to)
    {
        int last = (int)Stack().size() - 1;
        to = std::max(0, std::min(last, to));
        if (to == page) return;
        CloseEditor();
        page = to;
        Save();
        SetTimer(window, ScrollTimer, 15, nullptr);
    }

    void MakeFont()
    {
        if (noteFont) DeleteObject(noteFont);
        noteFont = CreateFontW(-(int)(12.5f * scale), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0,
                               CLEARTYPE_QUALITY, 0, L"Nunito Medium");
    }

    // Takes on the scale of the screen the widget is on, keeping its size in units. True if it changed.
    bool Rescale()
    {
        RECT place;
        GetWindowRect(window, &place);
        float now = ScaleAt(place);
        if (now == scale) return false;
        CloseEditor();
        scale = now;
        MakeFont();
        SetWindowPos(window, nullptr, 0, 0, (int)(width * scale), (int)(height * scale),
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return true;
    }

    // Settles the widget on whole icon cells and clears the icons from under it.
    void Settle()
    {
        Rescale();
        RECT place;
        GetWindowRect(window, &place);
        if (Space::Snap(place, (int)(Smallest * scale), (int)(Largest * scale), scale))
        {
            width = (place.right - place.left) / scale;
            height = (place.bottom - place.top) / scale;
            SetWindowPos(window, nullptr, place.left, place.top, place.right - place.left, place.bottom - place.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        GetWindowRect(window, &place);
        left = place.left;
        top = place.top;
        Render();
        Space::Reserve(place);
        Save();
    }

    void Click(POINT at)
    {
        std::vector<int> stack = Stack();
        if (page >= (int)stack.size()) return;
        if (stack[page] == Note) OpenEditor();
        // A click on a football page moves on to the next competition.
        if (stack[page] == Table) tableOf++;
        if (stack[page] == Results) resultsOf++;
        Render();
    }

    bool OnGrip(POINT at) { return at.x >= (width - Grip) * scale && at.y >= (height - Grip) * scale; }

    LRESULT CALLBACK Proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        POINT at = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        switch (message)
        {
        case WM_APP: // the editor lost the keyboard or was told to close
            CloseEditor();
            return 0;
        case WM_CTLCOLOREDIT:
            SetTextColor((HDC)wParam, RGB(240, 229, 207));
            SetBkColor((HDC)wParam, RGB(11, 14, 34));
            return (LRESULT)noteBrush;
        case WM_SETCURSOR:
        {
            POINT pointer;
            GetCursorPos(&pointer);
            ScreenToClient(hwnd, &pointer);
            SetCursor(LoadCursorW(nullptr, OnGrip(pointer) ? IDC_SIZENWSE : IDC_ARROW));
            return TRUE;
        }
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_LBUTTONDOWN:
            CloseEditor();
            GetCursorPos(&grabbed);
            GetWindowRect(hwnd, &before);
            sizing = OnGrip(at);
            moving = false;
            SetCapture(hwnd);
            return 0;
        case WM_MOUSEMOVE:
        {
            if (!hovering)
            {
                hovering = true;
                TRACKMOUSEEVENT track = { sizeof track, TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&track);
                Render();
            }
            if (GetCapture() != hwnd) return 0;
            POINT now;
            GetCursorPos(&now);
            int dx = now.x - grabbed.x, dy = now.y - grabbed.y;
            if (sizing)
            {
                width = std::max(Smallest, std::min(Largest, (before.right - before.left + dx) / scale));
                height = std::max(Smallest, std::min(Largest, (before.bottom - before.top + dy) / scale));
                Render();
            }
            else if (moving || std::abs(dx) > GetSystemMetrics(SM_CXDRAG) || std::abs(dy) > GetSystemMetrics(SM_CYDRAG))
            {
                moving = true;
                SetWindowPos(hwnd, nullptr, before.left + dx, before.top + dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            hovering = false;
            Render();
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture() != hwnd) return 0;
            ReleaseCapture();
            if (moving || sizing)
            {
                moving = sizing = false;
                Settle();
            }
            else Click(at);
            return 0;
        case WM_MOUSEWHEEL:
        {
            // One page for each notch; a touchpad's long swipe is held back to one page at a time.
            if (GetTickCount64() < wheelAfter) return 0;
            wheelSum += GET_WHEEL_DELTA_WPARAM(wParam);
            if (std::abs(wheelSum) < WHEEL_DELTA) return 0;
            Turn(page + (wheelSum < 0 ? 1 : -1));
            wheelSum = 0;
            wheelAfter = GetTickCount64() + 250;
            return 0;
        }
        case WM_TIMER:
            if (wParam == ScrollTimer)
            {
                scroll += (page - scroll) * 0.25f;
                if (std::fabs(page - scroll) < 0.005f) { scroll = (float)page; KillTimer(hwnd, ScrollTimer); }
                Render();
            }
            return 0;
        case WM_DESTROY:
            window = nullptr;
            editor = nullptr;
            return 0;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    // The window that holds the Desktop's icons. Owned by it, the widget stays when the Desktop is shown.
    HWND Desktop()
    {
        for (const wchar_t* kind : { L"Progman", L"WorkerW" })
            for (HWND top = nullptr; (top = FindWindowExW(nullptr, top, kind, nullptr)) != nullptr;)
                if (FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr)) return top;
        return nullptr;
    }

    // Makes the window match what is chosen. Also brings it back after Explorer restarts.
    void Match()
    {
        std::vector<int> stack = Stack();
        if (stack.empty())
        {
            CloseEditor();
            if (window) DestroyWindow(window);
            Space::Release();
            return;
        }
        page = std::max(0, std::min((int)stack.size() - 1, page));
        scroll = (float)page;
        HWND desktop = Desktop();
        if (window && desktop != owner) DestroyWindow(window);
        if (!window && desktop)
        {
            owner = desktop;
            RECT work;
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            int w = (int)(width * scale), h = (int)(height * scale);
            POINT corner = { left + w / 2, top + 10 };
            // Its size in pixels depends on the screen it was left on.
            scale = ScaleAt(MonitorFromPoint(corner, MONITOR_DEFAULTTOPRIMARY));
            MakeFont();
            w = (int)(width * scale), h = (int)(height * scale);
            if ((left == -1 && top == -1) || !MonitorFromPoint(corner, MONITOR_DEFAULTTONULL))
            {
                left = work.right - w - (int)(24 * scale);
                top = work.top + (int)(24 * scale);
            }
            window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"Kento.Widget", L"",
                                     WS_POPUP, left, top, w, h, desktop, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (window)
            {
                Settle();
                ShowWindow(window, SW_SHOWNOACTIVATE);
            }
        }
    }

    void CALLBACK EverySecond(HWND, UINT, UINT_PTR, DWORD)
    {
        std::vector<int> stack = Stack();
        if (chosen[Speed]) Measure();
        if (stack.empty()) return;
        if (!window || Desktop() != owner) Match();
        else if (!moving && !sizing && Rescale()) Settle(); // the screen's scale was changed
        else if (page < (int)stack.size() && stack[page] != Note && !moving) Render();
        // An icon dropped or appearing under the widget is moved aside, once the button is up. Looked
        // at every five seconds: it means asking Explorer about every icon on the Desktop.
        static int seconds = 0;
        if (window && ++seconds % 5 == 0 && GetAsyncKeyState(VK_LBUTTON) >= 0 && GetAsyncKeyState(VK_RBUTTON) >= 0)
        {
            RECT place;
            GetWindowRect(window, &place);
            Space::Reserve(place);
        }
    }
}

void Widgets::Start()
{
    WNDCLASSEXW kind = { sizeof kind };
    kind.lpfnWndProc = Proc;
    kind.hInstance = GetModuleHandleW(nullptr);
    kind.lpszClassName = L"Kento.Widget";
    RegisterClassExW(&kind);

    // The text box is Windows' own, so Nunito has to be handed to Windows too.
    if (HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(101), RT_RCDATA))
    {
        DWORD added = 0;
        AddFontMemResourceEx(LockResource(LoadResource(nullptr, found)), SizeofResource(nullptr, found), nullptr, &added);
    }
    noteBrush = CreateSolidBrush(RGB(11, 14, 34));

    Load();
    Match();
    SetTimer(nullptr, 0, 1000, EverySecond);
}

void Widgets::Stop()
{
    CloseEditor();
    SaveUsage();
}

bool Widgets::Blocked() { return Space::AutoArranged(); }

bool Widgets::Chosen(int kind) { return chosen[kind]; }

int Widgets::Offered() { return Tabs::Football() ? Count : Table; }

void Widgets::Refresh()
{
    CloseEditor();
    Match();
    Render();
}

void Widgets::Choose(int kind, bool on)
{
    CloseEditor();
    chosen[kind] = on;
    if (kind == Speed) lastTick = 0;
    if (on)
    {
        // Show what was just switched on.
        std::vector<int> stack = Stack();
        for (int i = 0; i < (int)stack.size(); i++)
            if (stack[i] == kind) page = i;
    }
    Match();
    Save();
    Render();
}
