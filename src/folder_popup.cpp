// The open folder: a navy window that opens over its icon, sized and animated like Prysm Folder.
#include "folders_internal.h"
#include "draw.h"
#include <shlwapi.h>
#include <cmath>
#include <map>

namespace {
    const float Cell = 88, CellHeight = 104, Head = 56, Pad = 14;
    const int Columns = 4, VisibleRows = 4;
    const UINT_PTR AnimateTimer = 1, CloseTimer = 2, ReloadTimer = 3, WatchTimer = 4, FadeTimer = 5, SlideTimer = 6;
    const DWORD FadeIn = 170, Rise = 230, FadeOut = 120;

    HWND window = nullptr;
    std::wstring file, id;
    std::vector<std::wstring> items;
    std::vector<Bitmap*> pictures;
    RECT anchor = {};
    float scale = 1, shown = 0;
    int top = 0, wheel = 0, hovered = -1, pressed = -1;
    POINT pressedAt = {};
    bool spring = false, busy = false, open = false, hadFocus = false;
    DWORD openedAt = 0, closedAt = 0;
    bool renaming = false, allChosen = false;
    std::wstring draft;    // the name being typed
    size_t caret = 0;
    std::wstring renamed;  // the item being renamed; empty when it is the folder
    bool menu = false;     // a right-click menu is up
    std::wstring menuFor;  // the item it is for; empty when it is the folder
    int menuHover = -1;
    POINT menuAt = {};
    float lift = 0;  // how far below its place the window still is, while it rises

    // Where each icon is drawn, as (column, row). While something is dragged over the folder they
    // slide apart to show where it would go.
    std::map<std::wstring, PointF> spots;
    std::wstring dragged;  // the item of this folder being dragged; it is not drawn
    int gap = -1;          // the place kept free for what is dragged, counted without it
    bool incoming = false; // something from elsewhere is over the folder, and may need a row more

    PointF Goal(int index)
    {
        auto held = std::find(items.begin(), items.end(), dragged);
        if (held != items.end() && index > (int)(held - items.begin())) index--;
        if (gap >= 0 && index >= gap) index++;
        return PointF((float)(index % Columns), (float)(index / Columns));
    }

    void Forget()
    {
        for (Bitmap* picture : pictures) delete picture;
        pictures.clear();
    }

    void Load()
    {
        Forget();
        items = Folders::Items(id);
        for (const std::wstring& item : items) pictures.push_back(Folders::Picture(item, (int)(48 * scale)));
        // Icons that were already there stay where they are drawn and slide on from there.
        std::map<std::wstring, PointF> before;
        before.swap(spots);
        for (int i = 0; i < (int)items.size(); i++)
        {
            auto was = before.find(items[i]);
            spots[items[i]] = was != before.end() ? was->second : Goal(i);
        }
        int rows = ((int)items.size() + Columns - 1) / Columns;
        top = std::max(0, std::min(top, rows - VisibleRows));
        hovered = -1;
    }

    SIZE Size()
    {
        int count = (int)items.size() + (incoming ? 1 : 0);
        int rows = std::max(1, std::min(VisibleRows, (count + Columns - 1) / Columns));
        return { (LONG)std::lround((Columns * Cell + 2 * Pad) * scale),
                 (LONG)std::lround((Head + rows * CellHeight + Pad) * scale) };
    }

    // Over the icon, centred on it, and kept on the screen: it opens where you clicked.
    POINT Place()
    {
        SIZE size = Size();
        MONITORINFO monitor = { sizeof monitor };
        GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& area = monitor.rcWork;
        int gap = (int)(8 * scale);
        int x = (anchor.left + anchor.right - size.cx) / 2;
        int y = (anchor.top + anchor.bottom - size.cy) / 2;
        x = std::max((int)area.left + gap, std::min(x, (int)area.right - (int)size.cx - gap));
        y = std::max((int)area.top + gap, std::min(y, (int)area.bottom - (int)size.cy - gap));
        return { x, y };
    }

    Rect CellAt(int index)
    {
        int slot = index - top * Columns;
        return Rect((int)((Pad + (slot % Columns) * Cell) * scale), (int)((Head + (slot / Columns) * CellHeight) * scale),
                    (int)(Cell * scale), (int)(CellHeight * scale));
    }

    Rect CloseBox()
    {
        return Rect((int)((Columns * Cell + 2 * Pad - 36) * scale), (int)(12 * scale), (int)(24 * scale), (int)(24 * scale));
    }

    // The name at the top; clicking it renames the folder.
    Rect TitleBox()
    {
        return Rect((int)((Pad + 2) * scale), (int)(12 * scale), (int)((Columns * Cell - 40) * scale), (int)(28 * scale));
    }

    int ItemAt(POINT at)
    {
        for (int i = top * Columns; i < (int)items.size() && i < (top + VisibleRows) * Columns; i++)
            if (CellAt(i).Contains(at.x, at.y)) return i;
        return -1;
    }

    void Text(Graphics& g, const std::wstring& text, float size, bool bold, const RectF& area, int alpha, StringAlignment align)
    {
        Color colour = Fade(Palette::Cream, alpha);
        if (Draw::NeedsRich(text) && Draw::Rich(g, text, size * scale, bold, area, colour, align, false)) return;
        Font font(Draw::Family(bold), size * scale, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        SolidBrush brush(colour);
        StringFormat format;
        format.SetAlignment(align);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        format.SetFormatFlags(StringFormatFlagsNoWrap);
        g.DrawString(text.c_str(), -1, &font, area, &format, &brush);
    }

    // A name under its icon, on up to two lines.
    void Label(Graphics& g, const std::wstring& text, const RectF& area)
    {
        Color colour = Fade(Palette::Cream, 230);
        if (Draw::NeedsRich(text) && Draw::Rich(g, text, 11 * scale, false, area, colour, StringAlignmentCenter, true)) return;
        Font font(Draw::Family(false), 11 * scale, FontStyleRegular, UnitPixel);
        SolidBrush brush(colour);
        StringFormat format;
        format.SetAlignment(StringAlignmentCenter);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        format.SetFormatFlags(StringFormatFlagsLineLimit);
        g.DrawString(text.c_str(), -1, &font, area, &format, &brush);
    }

    // Where a name is typed: at the top for the folder, under its icon for an item.
    Rect NameBox()
    {
        if (renamed.empty()) return TitleBox();
        auto found = std::find(items.begin(), items.end(), renamed);
        if (found == items.end()) return Rect();
        Rect cell = CellAt((int)(found - items.begin()));
        int width = (int)(168 * scale), margin = (int)(8 * scale);
        int x = std::max(margin, std::min(cell.X + (cell.Width - width) / 2, (int)Size().cx - margin - width));
        return Rect(x, cell.Y + (int)(62 * scale), width, (int)(26 * scale));
    }

    // The box being typed in, with its selection or caret; long names slide along.
    void Editor(Graphics& g, const Rect& box, float size, bool bold)
    {
        float u = scale;
        GraphicsPath shape;
        Draw::RoundedPath(shape, (float)box.X, (float)box.Y, (float)box.Width, (float)box.Height, 8 * u);
        SolidBrush solid(Palette::Body), tint(Fade(Palette::Cream, 30));
        g.FillPath(&solid, &shape);
        g.FillPath(&tint, &shape);

        Font font(Draw::Family(bold), size * u, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat format(StringFormat::GenericTypographic());
        format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces | StringFormatFlagsNoWrap);
        format.SetLineAlignment(StringAlignmentCenter);
        RectF inside(box.X + 6 * u, (float)box.Y, box.Width - 12 * u, (float)box.Height), measured;
        std::wstring before = allChosen ? draft : draft.substr(0, caret);
        g.MeasureString(before.c_str(), (INT)before.size(), &font, PointF(0, 0), &format, &measured);
        float slide = std::max(0.0f, measured.Width - inside.Width + 2 * u);

        GraphicsState kept = g.Save();
        g.SetClip(inside);
        if (allChosen)
        {
            SolidBrush chosen(Fade(Palette::Cream, 70));
            g.FillRectangle(&chosen, inside.X - slide, box.Y + 4 * u, measured.Width, box.Height - 8 * u);
        }
        RectF line(inside.X - slide, inside.Y, 4000, inside.Height);
        if (!Draw::NeedsRich(draft) ||
            !Draw::Rich(g, draft, size * u, bold, RectF(inside.X, inside.Y, inside.Width, inside.Height), Palette::Cream, StringAlignmentNear, false))
        {
            SolidBrush ink(Palette::Cream);
            g.DrawString(draft.c_str(), -1, &font, line, &format, &ink);
        }
        if (!allChosen)
        {
            SolidBrush bar(Palette::Cream);
            g.FillRectangle(&bar, inside.X - slide + measured.Width, box.Y + 5 * u, std::max(1.0f, u), box.Height - 10 * u);
        }
        g.Restore(kept);
    }

    const wchar_t* const ItemChoices[] = { L"Open", L"Rename", L"Move to Desktop" };
    const wchar_t* const FolderChoices[] = { L"Rename folder", L"Delete folder" };
    int Choices() { return menuFor.empty() ? 2 : 3; }

    // Drawn inside the folder, in its own colours, and kept within it.
    Rect MenuBox()
    {
        SIZE size = Size();
        int width = (int)(170 * scale), height = (int)((Choices() * 30 + 12) * scale), margin = (int)(6 * scale);
        return Rect(std::max(margin, std::min((int)menuAt.x, (int)size.cx - width - margin)),
                    std::max(margin, std::min((int)menuAt.y, (int)size.cy - height - margin)), width, height);
    }

    Rect ChoiceBox(int i)
    {
        Rect menu = MenuBox();
        return Rect(menu.X + (int)(6 * scale), menu.Y + (int)((6 + i * 30) * scale), menu.Width - (int)(12 * scale),
                    (int)(30 * scale));
    }

    int ChoiceAt(POINT at)
    {
        for (int i = 0; i < Choices(); i++)
            if (ChoiceBox(i).Contains(at.x, at.y)) return i;
        return -1;
    }

    void DrawMenu(Graphics& g)
    {
        float u = scale;
        Rect menu = MenuBox();
        bool round = Folders::Settings().rounded;
        GraphicsPath shape;
        Draw::RoundedPath(shape, (float)menu.X, (float)menu.Y, (float)menu.Width, (float)menu.Height, (round ? 14 : 6) * u);
        SolidBrush solid(Palette::Body), tint(Fade(Palette::Cream, 14));
        g.FillPath(&solid, &shape);
        g.FillPath(&tint, &shape);
        Pen edge(Fade(Palette::Cream, 60), std::max(1.0f, u));
        g.DrawPath(&edge, &shape);
        for (int i = 0; i < Choices(); i++)
        {
            Rect row = ChoiceBox(i);
            if (i == menuHover)
            {
                GraphicsPath lit;
                Draw::RoundedPath(lit, (float)row.X, (float)row.Y, (float)row.Width, (float)row.Height, (round ? 9 : 4) * u);
                SolidBrush brush(Fade(Palette::Cream, 36));
                g.FillPath(&brush, &lit);
            }
            Text(g, menuFor.empty() ? FolderChoices[i] : ItemChoices[i], 12.5f, false, RectF(row.X + 10 * u, (float)row.Y, row.Width - 12 * u, (float)row.Height),
                 255, StringAlignmentNear);
        }
    }

    void Render()
    {
        if (!window) return;
        SIZE size = Size();
        POINT position = Place(), origin = { 0, 0 };
        position.y += (LONG)std::lround(lift * scale);

        Bitmap bitmap(size.cx, size.cy, PixelFormat32bppPARGB);
        {
            Graphics g(&bitmap);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            float u = scale;
            GraphicsPath body;
            Draw::RoundedPath(body, 0.5f, 0.5f, size.cx - 1.0f, size.cy - 1.0f, (Folders::Settings().rounded ? 22 : 8) * u);
            SolidBrush fill(Palette::Body);
            g.FillPath(&fill, &body);
            Pen edge(Palette::Edge, std::max(1.0f, u));
            g.DrawPath(&edge, &body);

            if (renaming && renamed.empty()) Editor(g, TitleBox(), 15, true);
            else
            {
                Rect title = TitleBox();
                Text(g, Folders::NameOf(file), 15, true,
                     RectF(title.X + 4 * scale, (float)title.Y, title.Width - 8 * scale, (float)title.Height), 255, StringAlignmentNear);
            }
            Rect close = CloseBox();
            Text(g, L"\u00D7", 17, false, RectF((float)close.X, (float)close.Y, (float)close.Width, (float)close.Height), 170,
                 StringAlignmentCenter);

            if (items.empty() && !incoming)
                Text(g, L"Drag shortcuts here", 12, false, RectF(0, Head * u, (float)size.cx, CellHeight * u), 130,
                     StringAlignmentCenter);
            GraphicsState whole = g.Save();
            g.SetClip(RectF(0, Head * u, (float)size.cx, size.cy - Head * u - 1));
            for (int i = 0; i < (int)items.size(); i++)
            {
                if (items[i] == dragged) continue;
                PointF spot = spots[items[i]];
                if (spot.Y <= top - 1 || spot.Y >= top + VisibleRows) continue;
                Rect cell((int)((Pad + spot.X * Cell) * u), (int)((Head + (spot.Y - top) * CellHeight) * u),
                          (int)(Cell * u), (int)(CellHeight * u));
                if (i == hovered)
                {
                    GraphicsPath lit;
                    Draw::RoundedPath(lit, cell.X + 3 * u, (float)cell.Y, cell.Width - 6 * u, cell.Height - 4 * u, 14 * u);
                    SolidBrush brush(Fade(Palette::Cream, 24));
                    g.FillPath(&brush, &lit);
                }
                if (pictures[i]) g.DrawImage(pictures[i], Rect(cell.X + (cell.Width - (int)(48 * u)) / 2, cell.Y + (int)(12 * u),
                                                              (int)(48 * u), (int)(48 * u)));
                if (!(renaming && renamed == items[i])) Label(g, Folders::NameOf(items[i]), RectF(cell.X + 4 * u, cell.Y + 64 * u, cell.Width - 8 * u, 38 * u));
            }
            g.Restore(whole);
            int rows = ((int)items.size() + Columns - 1) / Columns;
            if (rows > VisibleRows)
            {
                float track = VisibleRows * CellHeight - 8, thumb = std::max(20.0f, track * VisibleRows / rows);
                float y = Head + (track - thumb) * top / (rows - VisibleRows);
                SolidBrush brush(Fade(Palette::Cream, 100));
                g.FillRectangle(&brush, size.cx - 8 * u, y * u, 3 * u, thumb * u);
            }
            if (renaming && !renamed.empty() && NameBox().Width) Editor(g, NameBox(), 12, false);
            if (menu) DrawMenu(g);
        }

        HDC screen = GetDC(nullptr);
        HDC memory = CreateCompatibleDC(screen);
        HBITMAP handle = nullptr;
        bitmap.GetHBITMAP(Color(0, 0, 0, 0), &handle);
        HGDIOBJ old = SelectObject(memory, handle);
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)std::lround(255 * shown), AC_SRC_ALPHA };
        UpdateLayeredWindow(window, screen, &position, &size, memory, &origin, 0, &blend, ULW_ALPHA);
        SelectObject(memory, old);
        DeleteObject(handle);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
    }

    // One step towards where the icons belong. True while any still has some way to go.
    bool Slide(float part)
    {
        bool moving = false;
        for (int i = 0; i < (int)items.size(); i++)
        {
            PointF& spot = spots[items[i]];
            PointF goal = Goal(i);
            spot.X += (goal.X - spot.X) * part;
            spot.Y += (goal.Y - spot.Y) * part;
            if (std::fabs(goal.X - spot.X) + std::fabs(goal.Y - spot.Y) < 0.02f) spot = goal;
            else moving = true;
        }
        return moving;
    }

    // The places have changed: slide there, or jump when animation is off.
    void Rearrange()
    {
        if (!Folders::Settings().animate) Slide(1);
        else SetTimer(window, SlideTimer, 15, nullptr);
        Render();
    }

    void BeginRename(const std::wstring& item = L"")
    {
        renaming = allChosen = true;
        renamed = item;
        draft = Folders::NameOf(item.empty() ? file : item);
        caret = draft.size();
        spring = false;
        Render();
    }

    void EndRename(bool keep)
    {
        if (!renaming) return;
        renaming = false;
        std::wstring item = renamed, name = Trim(draft);
        renamed.clear();
        while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
        if (keep && !name.empty() && name != Folders::NameOf(item.empty() ? file : item))
        {
            if (!item.empty())
            {
                Folders::Rename(id, item, name);
                Folders::Scan();
                if (open) Load();
            }
            else
            {
                // The folder's file gets the new name; what is inside goes by id, so it stays put.
                std::wstring stem = file.substr(0, file.find_last_of(L'\\') + 1) + name, target = stem + L".kfolder";
                // A name another folder has gets a number. Changing only capitals is this same file.
                for (int i = 2; Exists(target) && _wcsicmp(target.c_str(), file.c_str()) != 0; i++)
                    target = stem + L" (" + std::to_wstring(i) + L").kfolder";
                if (MoveFileW(file.c_str(), target.c_str()))
                {
                    SHChangeNotify(SHCNE_RENAMEITEM, SHCNF_PATHW, file.c_str(), target.c_str());
                    file = target;
                    Folders::Scan();
                }
            }
        }
        if (open) Render();
    }

    void Insert(const std::wstring& typed)
    {
        std::wstring clean;
        for (wchar_t c : typed)
            if (c >= 32 && !wcschr(L"\\/:*?\"<>|", c)) clean += c;
        if (clean.empty()) return;
        if (allChosen) { draft.clear(); caret = 0; allChosen = false; }
        if (draft.size() + clean.size() > 80) return;
        draft.insert(caret, clean);
        caret += clean.size();
        Render();
    }

    void Paste()
    {
        if (!OpenClipboard(window)) return;
        std::wstring text;
        HANDLE data = GetClipboardData(CF_UNICODETEXT);
        const wchar_t* locked = data ? (const wchar_t*)GlobalLock(data) : nullptr;
        if (locked) { text = locked; GlobalUnlock(data); }
        CloseClipboard();
        Insert(text.substr(0, text.find_first_of(L"\r\n")));
    }

    // One character left or right of the caret; an emoji counts as one.
    size_t Step(size_t from, int way)
    {
        if (way < 0 && from > 0) from -= from > 1 && IS_LOW_SURROGATE(draft[from - 1]) ? 2 : 1;
        if (way > 0 && from < draft.size()) from += IS_HIGH_SURROGATE(draft[from]) && from + 1 < draft.size() ? 2 : 1;
        return from;
    }

    void Key(WPARAM key)
    {
        if (key == VK_RETURN) EndRename(true);
        else if (key == VK_ESCAPE) EndRename(false);
        else if (GetKeyState(VK_CONTROL) < 0)
        {
            if (key == 'A') { allChosen = true; Render(); }
            if (key == 'V') Paste();
            if (key == VK_BACK)
            {
                size_t from = allChosen ? 0 : WordStart(draft, caret);
                draft.erase(from, allChosen ? draft.size() : caret - from);
                caret = from;
                allChosen = false;
                Render();
            }
        }
        else if (key == VK_LEFT || key == VK_RIGHT || key == VK_HOME || key == VK_END)
        {
            if (key == VK_HOME) caret = 0;
            else if (key == VK_END) caret = draft.size();
            else if (!allChosen) caret = Step(caret, key == VK_LEFT ? -1 : 1);
            else caret = key == VK_LEFT ? 0 : draft.size();
            allChosen = false;
            Render();
        }
        else if (key == VK_BACK || key == VK_DELETE)
        {
            if (allChosen) { draft.clear(); caret = 0; allChosen = false; }
            else
            {
                size_t from = key == VK_BACK ? Step(caret, -1) : caret, to = key == VK_BACK ? caret : Step(caret, 1);
                draft.erase(from, to - from);
                caret = from;
            }
            Render();
        }
    }

    // Fades in while rising into place, with a small overshoot.
    void Animate()
    {
        DWORD passed = GetTickCount() - openedAt;
        float fade = std::min(1.0f, passed / (float)FadeIn), rise = std::min(1.0f, passed / (float)Rise), back = rise - 1;
        shown = 1 - (1 - fade) * (1 - fade) * (1 - fade);
        lift = 10 * (1 - (1 + 2.2f * back * back * back + 1.2f * back * back));
        if (fade >= 1 && rise >= 1) { KillTimer(window, AnimateTimer); shown = 1; lift = 0; }
        Render();
    }

    void Hide()
    {
        KillTimer(window, FadeTimer);
        ShowWindow(window, SW_HIDE);
        KillTimer(window, SlideTimer);
        Forget();
        items.clear();
        spots.clear();
    }

    void Fade_()
    {
        float part = std::min(1.0f, (GetTickCount() - closedAt) / (float)FadeOut);
        if (part >= 1) { Hide(); return; }
        BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)std::lround(255 * shown * (1 - part * part)), AC_SRC_ALPHA };
        UpdateLayeredWindow(window, nullptr, nullptr, nullptr, nullptr, nullptr, 0, &blend, ULW_ALPHA);
    }

    // Closes once another window comes to the front. Clicks on windows run as administrator never
    // reach the mouse watch, and Alt+Tab is no click at all.
    void Watch()
    {
        HWND front = GetForegroundWindow();
        if (front == window) { hadFocus = true; return; }
        if (!front || busy || spring || GetTickCount() - openedAt < 300) return;
        wchar_t kind[32] = L"";
        GetClassNameW(front, kind, 32);
        bool desktop = wcscmp(kind, L"Progman") == 0 || wcscmp(kind, L"WorkerW") == 0;
        if (hadFocus || !desktop) Folders::Close();
    }

    // Windows only lets the program in front hand over the keyboard, so borrow its turn.
    void TakeFocus()
    {
        DWORD front = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), mine = GetCurrentThreadId();
        bool joined = front && front != mine && AttachThreadInput(mine, front, TRUE);
        SetForegroundWindow(window);
        if (joined) AttachThreadInput(mine, front, FALSE);
        // Letting go of the other program's turn can leave no window with the keyboard.
        SetFocus(window);
    }

    void Launch(const std::wstring& path)
    {
        ShellExecuteW(nullptr, nullptr, path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void DragOut(int index)
    {
        std::wstring path = items[index];
        IShellItem* item = nullptr;
        if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item)))) return;
        IDataObject* data = nullptr;
        if (SUCCEEDED(item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data))))
        {
            busy = true;
            hovered = -1;
            dragged = path;
            Folders::InternalDrag(true);
            DWORD effect = 0;
            SHDoDragDrop(window, data, nullptr, DROPEFFECT_MOVE | DROPEFFECT_COPY | DROPEFFECT_LINK, &effect);
            Folders::InternalDrag(false);
            busy = false;
            dragged.clear(); // dropped elsewhere or given up: the others make room for it again
            gap = -1;
            data->Release();
        }
        item->Release();
        // Explorer may still be moving it; the controller's timer redraws the icon.
        if (open) { Load(); Rearrange(); SetTimer(window, ReloadTimer, 700, nullptr); }
    }

    void DeleteFolder()
    {
        Render(); // without the menu
        busy = true; // a message may come up, which must not close the folder
        std::wstring stuck;
        bool restored = true;
        bool gone = Folders::Delete(file, window, stuck, restored);
        Folders::Scan();
        if (!gone)
        {
            std::wstring why = L"\u201C" + Folders::NameOf(stuck) + L"\u201D could not be moved. It may be open in another program.\n\n"
                               L"Close it, then delete the folder again.\n\n";
            why += restored ? L"The folder was not deleted, and everything is still in it."
                            : L"The folder was not deleted. Some things are now on the Desktop.";
            MessageBoxW(window, why.c_str(), L"Folder not deleted", MB_OK | MB_ICONWARNING);
        }
        busy = false;
        if (gone) Folders::Close();
        else if (open) { Load(); Rearrange(); }
    }

    void Choose(int choice)
    {
        std::wstring path = menuFor;
        menu = false;
        menuFor.clear();
        if (path.empty())
        {
            if (choice == 0) { TakeFocus(); BeginRename(); return; }
            if (choice == 1) { DeleteFolder(); return; }
            Render();
            return;
        }
        if (choice == 0) { Launch(path); Folders::Close(); return; }
        if (choice == 1) { TakeFocus(); BeginRename(path); return; }
        if (choice == 2)
        {
            Folders::MoveInto(Folders::Desktop(false), { path }, window);
            Folders::Scan();
            if (open) Load();
        }
        if (open) Render();
    }

    LRESULT CALLBACK Proc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam)
    {
        POINT at = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        switch (message)
        {
        case WM_TIMER:
            if (wParam == AnimateTimer) Animate();
            else if (wParam == CloseTimer) Folders::Close();
            else if (wParam == WatchTimer) Watch();
            else if (wParam == FadeTimer) Fade_();
            else if (wParam == SlideTimer)
            {
                if (!Slide(0.3f)) KillTimer(handle, SlideTimer);
                Render();
            }
            else { KillTimer(handle, wParam); Load(); Render(); }
            return 0;
        case WM_MOUSEMOVE:
        {
            if (menu)
            {
                int over = ChoiceAt(at);
                if (over != menuHover) { menuHover = over; Render(); }
                return 0;
            }
            if (pressed >= 0 && (wParam & MK_LBUTTON) &&
                (abs(at.x - pressedAt.x) > GetSystemMetrics(SM_CXDRAG) || abs(at.y - pressedAt.y) > GetSystemMetrics(SM_CYDRAG)))
            {
                int index = pressed;
                pressed = -1;
                DragOut(index);
                return 0;
            }
            int under = ItemAt(at);
            if (under != hovered) { hovered = under; Render(); }
            TRACKMOUSEEVENT track = { sizeof track, TME_LEAVE, handle, 0 };
            TrackMouseEvent(&track);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (hovered != -1) { hovered = -1; Render(); }
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            // While the menu is up a click only chooses from it or puts it away.
            if (menu)
            {
                pressed = -1;
                Choose(MenuBox().Contains(at.x, at.y) ? ChoiceAt(at) : -1);
                return 0;
            }
            if (renaming && !renamed.empty() && NameBox().Contains(at.x, at.y))
            {
                allChosen = false;
                caret = draft.size();
                Render();
                return 0;
            }
            if (CloseBox().Contains(at.x, at.y)) { Folders::Close(); return 0; }
            if (TitleBox().Contains(at.x, at.y))
            {
                TakeFocus();
                if (renaming && !renamed.empty()) EndRename(true);
                if (!renaming) BeginRename();
                else { allChosen = false; caret = draft.size(); Render(); }
                return 0;
            }
            EndRename(true);
            pressed = ItemAt(at);
            pressedAt = at;
            return 0;
        case WM_LBUTTONUP:
            if (pressed >= 0 && pressed == ItemAt(at) && GetTickCount() - openedAt > GetDoubleClickTime()) { Launch(items[pressed]); Folders::Close(); }
            pressed = -1;
            return 0;
        case WM_RBUTTONUP:
        {
            EndRename(true);
            int item = ItemAt(at);
            menu = true;
            menuFor = item < 0 ? L"" : items[item];
            menuAt = at;
            menuHover = hovered = -1;
            Render();
            return 0;
        }
        case WM_MOUSEWHEEL:
        {
            menu = false;
            menuFor.clear();
            EndRename(true);
            wheel += GET_WHEEL_DELTA_WPARAM(wParam);
            int rows = wheel / WHEEL_DELTA;
            if (rows == 0) return 0;
            wheel -= rows * WHEEL_DELTA;
            int last = std::max(0, ((int)items.size() + Columns - 1) / Columns - VisibleRows);
            top = std::max(0, std::min(last, top - rows));
            Render();
            return 0;
        }
        case WM_KEYDOWN:
            if (renaming) Key(wParam);
            else if (wParam == VK_ESCAPE && menu) { menu = false; menuFor.clear(); Render(); }
            else if (wParam == VK_ESCAPE) Folders::Close();
            else if (wParam == VK_F2) BeginRename();
            return 0;
        case WM_CHAR:
            if (renaming && wParam != 127) Insert(std::wstring(1, (wchar_t)wParam)); // 127: Ctrl+Backspace
            return 0;
        case WM_SETCURSOR:
        {
            POINT pointer = {};
            GetCursorPos(&pointer);
            ScreenToClient(handle, &pointer);
            bool typing = renaming && !renamed.empty() && NameBox().Contains(pointer.x, pointer.y);
            if (!typing && !(!menu && TitleBox().Contains(pointer.x, pointer.y))) break;
            SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
            return TRUE;
        }
        }
        return DefWindowProcW(handle, message, wParam, lParam);
    }

    void Create()
    {
        if (window) return;
        WNDCLASSW kind = {};
        kind.style = CS_DBLCLKS;
        kind.lpfnWndProc = Proc;
        kind.hInstance = GetModuleHandleW(nullptr);
        kind.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        kind.lpszClassName = L"Kento.FolderPopup";
        RegisterClassW(&kind);
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kind.lpszClassName, L"Kento folder",
                                 WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, kind.hInstance, nullptr);
        RegisterDragDrop(window, Folders::NewDropTarget(window, true));
    }
}

void Folders::Open(const std::wstring& path, const RECT& iconRect, bool bySpring)
{
    std::wstring found = IdOf(path);
    if (found.empty()) return;
    Create();
    EndRename(true);
    KillTimer(window, CloseTimer);
    KillTimer(window, FadeTimer);
    scale = ScaleAt(iconRect); // the screen the folder's icon is on
    file = path;
    id = found;
    anchor = iconRect;
    spring = bySpring;
    top = wheel = 0;
    pressed = -1;
    menu = incoming = false;
    menuFor.clear();
    dragged.clear();
    gap = -1;
    spots.clear();
    KillTimer(window, SlideTimer);
    open = true;
    Load();
    hadFocus = false;
    openedAt = GetTickCount();
    bool animate = Settings().animate;
    shown = animate ? 0.0f : 1.0f;
    lift = animate ? 10.0f : 0.0f;
    Render();
    ShowWindow(window, bySpring ? SW_SHOWNOACTIVATE : SW_SHOW);
    if (!bySpring) TakeFocus();
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (animate) SetTimer(window, AnimateTimer, 10, nullptr);
    SetTimer(window, WatchTimer, 150, nullptr);
}

void Folders::Close()
{
    if (!open) return;
    open = false;
    menu = false;
    menuFor.clear();
    EndRename(true);
    KillTimer(window, AnimateTimer);
    KillTimer(window, CloseTimer);
    KillTimer(window, ReloadTimer);
    KillTimer(window, WatchTimer);
    if (!Settings().animate) { Hide(); return; }
    closedAt = GetTickCount();
    SetTimer(window, FadeTimer, 10, nullptr);
}

bool Folders::IsOpen() { return open; }
bool Folders::IsOpen(const std::wstring& path) { return open && _wcsicmp(path.c_str(), file.c_str()) == 0; }
bool Folders::PopupBusy() { return busy; }

RECT Folders::PopupRect()
{
    RECT rect = {};
    if (open) GetWindowRect(window, &rect);
    return rect;
}

void Folders::Refresh()
{
    if (!open) return;
    incoming = false; // what was on its way has arrived
    gap = -1;
    Load();
    Rearrange();
}

void Folders::DragOverPopup(const std::vector<std::wstring>& paths, POINT at)
{
    if (!open) return;
    ScreenToClient(window, &at);
    bool own = paths.size() == 1 && std::find(items.begin(), items.end(), paths[0]) != items.end();
    int others = (int)items.size() - (own ? 1 : 0);
    int column = std::max(0, std::min(Columns - 1, (int)std::floor((at.x / scale - Pad) / Cell)));
    int row = std::max(0, std::min(VisibleRows - 1, (int)std::floor((at.y / scale - Head) / CellHeight)));
    int place = std::min(others, (top + row) * Columns + column);
    if (place == gap && incoming == !own) return;
    if (own) dragged = paths[0];
    incoming = !own;
    gap = place;
    Rearrange();
}

void Folders::DragLeftPopup()
{
    if (!open || (gap < 0 && !incoming)) return;
    incoming = false;
    gap = -1;
    Rearrange();
}

// A folder that sprang open for a drag goes away once the drag is over.
void Folders::DragEnded()
{
    if (open && spring) SetTimer(window, CloseTimer, 900, nullptr);
}

bool Folders::PopupAccepts(const std::vector<std::wstring>& paths) { return open && Accepts(paths); }

void Folders::DropOnPopup(const std::vector<std::wstring>& paths, POINT at)
{
    if (!open || paths.empty()) return;
    DragOverPopup(paths, at);
    ScreenToClient(window, &at);
    std::wstring store = Store(id);
    size_t place = (size_t)std::max(0, gap);
    // Something from this folder dropped inside it is being put in a new place.
    auto held = std::find(items.begin(), items.end(), paths[0]);
    if (paths.size() == 1 && held != items.end())
    {
        // Reorder counts among all the items, the dragged one included.
        size_t from = held - items.begin();
        Reorder(id, paths[0], place >= from ? place + 1 : place);
        // It glides in from where it was let go.
        spots[paths[0]] = PointF((at.x / scale - Pad) / Cell - 0.5f, (at.y / scale - Head) / CellHeight - 0.5f + top);
        dragged.clear();
        Refresh();
        return;
    }
    // Moved after the drop returns, so a permission question never freezes where it came from. The
    // place stays free until then.
    PostMessageW(Controller(), MoveMessage, 0, (LPARAM)new Move{ store, paths, place });
}
