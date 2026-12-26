// The Desktop draws its icons in one window, so the widget makes room by moving them.
// Where each one was is remembered, and it goes back when the widget no longer needs the place.
#include "space.h"
#include "folders_internal.h"
#include <shlwapi.h>
#include <cmath>

namespace {
    struct Icon { PITEMID_CHILD item; std::wstring path; POINT at; };
    struct Moved { std::wstring path; POINT from, to; };

    std::wstring MovedFile() { return DataFolder() + L"\\moved.txt"; }

    std::vector<Moved> Remembered()
    {
        std::vector<Moved> moved;
        std::vector<std::wstring> lines;
        if (!ReadLines(MovedFile(), lines)) return moved;
        for (size_t i = 0; i + 4 < lines.size(); i += 5)
            moved.push_back({ lines[i], { _wtoi(lines[i + 1].c_str()), _wtoi(lines[i + 2].c_str()) },
                              { _wtoi(lines[i + 3].c_str()), _wtoi(lines[i + 4].c_str()) } });
        return moved;
    }

    void Remember(const std::vector<Moved>& moved)
    {
        std::vector<std::wstring> lines;
        for (const Moved& m : moved)
            for (const std::wstring& line : { m.path, std::to_wstring(m.from.x), std::to_wstring(m.from.y),
                                              std::to_wstring(m.to.x), std::to_wstring(m.to.y) })
                lines.push_back(line);
        EnsureDataFolder();
        WriteLines(MovedFile(), lines);
    }

    // The Desktop as it is now. Positions are in its own coordinates.
    struct Sheet
    {
        IFolderView* view = nullptr;
        HWND list = nullptr;
        POINT cell = {}, origin = {};
        // What an icon and its name cover, measured from the icon's position.
        RECT seen = {};
        std::vector<Icon> icons;

        bool Read()
        {
            view = Folders::DesktopView();
            list = Folders::DesktopList();
            if (!view || !list || FAILED(view->GetSpacing(&cell)) || cell.x <= 0 || cell.y <= 0) return false;
            // The picture is a little inside its square, and the name is one line under it.
            int size = 48;
            IFolderView2* more = nullptr;
            if (SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&more))))
            {
                FOLDERVIEWMODE mode;
                more->GetViewModeAndIconSize(&mode, &size);
                more->Release();
            }
            HDC screen = GetDC(nullptr);
            float scale = GetDeviceCaps(screen, LOGPIXELSX) / 96.0f;
            ReleaseDC(nullptr, screen);
            LONG picture = std::lround(size * scale), margin = picture / 36, above = std::lround(10 * scale / 3);
            seen = { margin, above + margin, picture - margin, above + picture + std::lround(17 * scale) };
            IShellFolder* folder = nullptr;
            int count = 0;
            if (FAILED(view->GetFolder(IID_PPV_ARGS(&folder)))) return false;
            view->ItemCount(SVGIO_ALLVIEW, &count);
            for (int i = 0; i < count; i++)
            {
                Icon icon = {};
                if (FAILED(view->Item(i, &icon.item))) continue;
                STRRET name = {};
                wchar_t path[MAX_PATH] = L"";
                if (SUCCEEDED(folder->GetDisplayNameOf(icon.item, SHGDN_FORPARSING, &name)) &&
                    SUCCEEDED(StrRetToBufW(&name, icon.item, path, MAX_PATH)) &&
                    SUCCEEDED(view->GetItemPosition(icon.item, &icon.at)))
                {
                    icon.path = path;
                    icons.push_back(icon);
                }
                else CoTaskMemFree(icon.item);
            }
            folder->Release();
            if (!icons.empty())
                origin = { ((icons[0].at.x % cell.x) + cell.x) % cell.x, ((icons[0].at.y % cell.y) + cell.y) % cell.y };
            return true;
        }

        ~Sheet()
        {
            for (Icon& icon : icons) CoTaskMemFree(icon.item);
            if (view) view->Release();
        }

        void Move(Icon& icon, POINT to)
        {
            LPCITEMIDLIST items[] = { icon.item };
            view->SelectAndPositionItems(1, items, &to, SVSI_POSITIONITEM);
            icon.at = to;
        }

        RECT ToList(RECT place) const
        {
            MapWindowPoints(nullptr, list, (POINT*)&place, 2);
            return place;
        }

        // An icon standing at 'at' would be at least a quarter under the rectangle, both ways.
        bool Under(POINT at, const RECT& area) const
        {
            LONG across = std::min<LONG>(at.x + cell.x, area.right) - std::max<LONG>(at.x, area.left);
            LONG downward = std::min<LONG>(at.y + cell.y, area.bottom) - std::max<LONG>(at.y, area.top);
            return across > cell.x / 4 && downward > cell.y / 4;
        }

        bool Taken(POINT at) const
        {
            for (const Icon& icon : icons)
                if (std::abs(icon.at.x - at.x) < cell.x / 2 && std::abs(icon.at.y - at.y) < cell.y / 2) return true;
            return false;
        }

        // The empty cell nearest to `from`, on the same screen and outside 'area'.
        bool Free(POINT from, const RECT& area, const RECT& work, POINT& found) const
        {
            double best = -1;
            for (LONG x = origin.x + (work.left - origin.x) / cell.x * cell.x; x + seen.right <= work.right; x += cell.x)
                for (LONG y = origin.y + (work.top - origin.y) / cell.y * cell.y; y + seen.bottom <= work.bottom; y += cell.y)
                {
                    POINT at = { x, y };
                    if (x < work.left || y < work.top || Under(at, area) || Taken(at)) continue;
                    double distance = std::hypot((double)(x - from.x), (double)(y - from.y));
                    if (best < 0 || distance < best) { best = distance; found = at; }
                }
            return best >= 0;
        }
    };

    RECT WorkArea(const RECT& place)
    {
        MONITORINFO info = { sizeof info };
        GetMonitorInfoW(MonitorFromRect(&place, MONITOR_DEFAULTTONEAREST), &info);
        return info.rcWork;
    }

    // Puts back the icons whose own place is free. 'area' is empty when nothing is reserved.
    void Return(Sheet& sheet, std::vector<Moved>& moved, const RECT& area)
    {
        for (size_t i = 0; i < moved.size();)
        {
            Icon* icon = nullptr;
            for (Icon& other : sheet.icons)
                if (other.path == moved[i].path) icon = &other;
            // Gone, or moved since by hand: it is left where it is.
            bool stays = icon && std::abs(icon->at.x - moved[i].to.x) < sheet.cell.x / 2 &&
                         std::abs(icon->at.y - moved[i].to.y) < sheet.cell.y / 2;
            if (stays && !sheet.Under(moved[i].from, area) && !sheet.Taken(moved[i].from))
            {
                sheet.Move(*icon, moved[i].from);
                stays = false;
            }
            if (stays) i++;
            else moved.erase(moved.begin() + i);
        }
    }
}

bool Space::Snap(RECT& place, int smallest, int largest, float scale)
{
    Sheet sheet;
    if (!sheet.Read()) return false;
    RECT work = sheet.ToList(WorkArea(place)), now = sheet.ToList(place);
    // One direction: n cells reach from the first one's near edge to the last one's far edge.
    auto fit = [&](LONG& from, LONG& to, LONG origin, LONG cell, LONG near_, LONG far_, LONG low, LONG high) {
        LONG one = far_ - near_;
        LONG least = 1 + std::max<LONG>(0, (smallest - one + cell - 1) / cell);
        LONG most = std::max<LONG>(least, 1 + (largest - one) / cell);
        LONG cells = std::max(least, std::min(most, 1 + (LONG)std::lround((to - from - one) / (double)cell)));
        LONG first = (LONG)std::ceil((low - origin - near_) / (double)cell);
        LONG last = (LONG)std::floor((high - origin - far_) / (double)cell) - (cells - 1);
        LONG at = std::max(first, std::min(last, (LONG)std::lround((from - origin - near_) / (double)cell)));
        from = origin + at * cell + near_;
        to = origin + (at + cells - 1) * cell + far_;
    };
    fit(now.left, now.right, sheet.origin.x, sheet.cell.x, sheet.seen.left, sheet.seen.right, work.left, work.right);
    fit(now.top, now.bottom, sheet.origin.y, sheet.cell.y, sheet.seen.top, sheet.seen.bottom, work.top, work.bottom);
    place = now;
    MapWindowPoints(sheet.list, nullptr, (POINT*)&place, 2);
    return true;
}

void Space::Reserve(const RECT& place)
{
    Sheet sheet;
    if (!sheet.Read() || sheet.view->GetAutoArrange() == S_OK) return;
    RECT area = sheet.ToList(place), work = sheet.ToList(WorkArea(place));
    std::vector<Moved> moved = Remembered();
    size_t before = moved.size();
    Return(sheet, moved, area);
    bool changed = moved.size() != before;
    for (Icon& icon : sheet.icons)
    {
        POINT to;
        if (!sheet.Under(icon.at, area) || !sheet.Free(icon.at, area, work, to)) continue;
        bool known = false;
        for (Moved& m : moved)
            if (m.path == icon.path) { m.to = to; known = true; }
        if (!known) moved.push_back({ icon.path, icon.at, to });
        sheet.Move(icon, to);
        changed = true;
    }
    if (changed) Remember(moved);
}

void Space::Release()
{
    std::vector<Moved> moved = Remembered();
    if (moved.empty()) return;
    Sheet sheet;
    if (!sheet.Read()) return;
    Return(sheet, moved, RECT{});
    Remember(moved);
}

bool Space::AutoArranged()
{
    IFolderView* view = Folders::DesktopView();
    bool on = view && view->GetAutoArrange() == S_OK;
    if (view) view->Release();
    return on;
}
