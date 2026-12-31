// Folders on disk. A folder is "Name.kfolder" on the Desktop: an ordinary .ico picture of what
// is inside, with the folder's id near the start and again at the end. The contents live in "Kento Folders\<id>" in your
// user folder. Nothing is ever overwritten or deleted: taking a folder off the Desktop puts
// its contents back there.
#include "folders_internal.h"
#include "draw.h"
#include <shlwapi.h>
#include <map>

namespace {
    const wchar_t* Extension = L".kfolder";
    const wchar_t* ProgId = L"Kento.Folder";
    const char Marker[] = "\nKENTOFOLDER id=";

    Folders::Look look;
    HWND controller = nullptr;
    std::map<std::wstring, unsigned long long> drawn;  // file -> what its icon was last drawn from
    std::map<std::wstring, int> missing;               // id -> scans without a file on the Desktop
    // A deleted folder with something in it that would not move back, as it is open elsewhere.
    struct Retry { ULONGLONG at, wait; };
    std::map<std::wstring, Retry> retries;             // id -> when to try again
    const ULONGLONG FirstWait = 15000, LongestWait = 10 * 60000;

    std::wstring SettingsFile() { return DataFolder() + L"\\folders.txt"; }
    std::wstring OrderFile(const std::wstring& id) { return DataFolder() + L"\\folders\\" + id + L".order"; }
    std::wstring Template() { return DataFolder() + L"\\Template" + Extension; }

    std::wstring Known(REFKNOWNFOLDERID folder)
    {
        PWSTR path = nullptr;
        std::wstring result;
        if (SUCCEEDED(SHGetKnownFolderPath(folder, 0, nullptr, &path))) result = path;
        CoTaskMemFree(path);
        return result;
    }

    std::wstring Root() { return Known(FOLDERID_Profile) + L"\\Kento Folders"; }

    std::wstring Parent(const std::wstring& path) { return path.substr(0, path.find_last_of(L'\\')); }
    std::wstring Leaf(const std::wstring& path) { return path.substr(path.find_last_of(L'\\') + 1); }

    bool EndsWith(const std::wstring& text, const wchar_t* end)
    {
        size_t length = wcslen(end);
        return text.size() >= length && _wcsicmp(text.c_str() + text.size() - length, end) == 0;
    }

    // False only when the folder could not be read, which is not the same as empty.
    bool Listing(const std::wstring& directory, const wchar_t* pattern, std::vector<WIN32_FIND_DATAW>& found)
    {
        WIN32_FIND_DATAW data;
        HANDLE search = FindFirstFileW((directory + L"\\" + pattern).c_str(), &data);
        if (search == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
        do
        {
            if (wcscmp(data.cFileName, L".") != 0 && wcscmp(data.cFileName, L"..") != 0) found.push_back(data);
        } while (FindNextFileW(search, &data));
        bool whole = GetLastError() == ERROR_NO_MORE_FILES;
        FindClose(search);
        return whole;
    }

    bool ReadBytes(const std::wstring& file, std::string& bytes)
    {
        HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return false;
        DWORD size = GetFileSize(handle, nullptr), read = 0;
        bool ok = size < 4 * 1024 * 1024;
        if (ok)
        {
            bytes.resize(size);
            ok = size == 0 || (ReadFile(handle, &bytes[0], size, &read, nullptr) && read == size);
        }
        CloseHandle(handle);
        return ok;
    }

    std::wstring IdIn(const std::string& bytes)
    {
        // The last whole one: a write that was cut off can leave half of one at the end.
        for (size_t at = bytes.rfind(Marker); at != std::string::npos; at = at ? bytes.rfind(Marker, at - 1) : std::string::npos)
        {
            std::wstring id;
            for (size_t i = at + sizeof Marker - 1; i < bytes.size() && isxdigit((unsigned char)bytes[i]); i++) id += (wchar_t)bytes[i];
            if (id.size() == 16) return id;
        }
        return L"";
    }

    // ---- The icon ------------------------------------------------------------------------------

    std::string Png(Bitmap& bitmap)
    {
        static const CLSID png = { 0x557cf406, 0x1a04, 0x11d3, { 0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e } };
        std::string bytes;
        IStream* stream = nullptr;
        if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return bytes;
        if (bitmap.Save(stream, &png) == Ok)
        {
            STATSTG info = {};
            stream->Stat(&info, STATFLAG_NONAME);
            bytes.resize((size_t)info.cbSize.QuadPart);
            LARGE_INTEGER start = {};
            stream->Seek(start, STREAM_SEEK_SET, nullptr);
            ULONG read = 0;
            stream->Read(&bytes[0], (ULONG)bytes.size(), &read);
        }
        stream->Release();
        return bytes;
    }

    // A rounded tile holding a small grid of the first things inside. The note goes between the list
    // of pictures and the pictures; start becomes the length up to and including it.
    std::string Icon(const std::vector<Bitmap*>& pictures, const std::string& note, size_t& start)
    {
        const int sizes[] = { 256, 64, 48, 32, 24, 16 };
        std::vector<std::string> images;
        for (int size : sizes)
        {
            Bitmap bitmap(size, size, PixelFormat32bppARGB);
            {
                Graphics g(&bitmap);
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
                float s = (float)size, edge = s * 0.04f, side = s - 2 * edge;
                GraphicsPath tile;
                Draw::RoundedPath(tile, edge, edge, side, side, look.rounded ? s * 0.24f : s * 0.09f);
                SolidBrush body(Palette::Body);
                g.FillPath(&body, &tile);
                Pen line(Fade(Palette::Cream, 90), std::max(1.0f, s / 96));
                g.DrawPath(&line, &tile);

                int across = look.grid == 3 && pictures.size() > 4 && size >= 48 ? 3 : 2;
                float inset = s * 0.15f, gap = s * 0.055f, cell = (s - 2 * inset - (across - 1) * gap) / across;
                SolidBrush blank(Fade(Palette::Cream, 28));
                for (int i = 0; i < across * across; i++)
                {
                    RectF box(inset + (i % across) * (cell + gap), inset + (i / across) * (cell + gap), cell, cell);
                    if (i < (int)pictures.size() && pictures[i]) g.DrawImage(pictures[i], box);
                    else
                    {
                        GraphicsPath slot;
                        Draw::RoundedPath(slot, box.X, box.Y, box.Width, box.Height, cell * 0.24f);
                        g.FillPath(&blank, &slot);
                    }
                }
            }
            images.push_back(Png(bitmap));
        }

        std::string ico;
        auto put = [&](unsigned value, int bytes) { for (int i = 0; i < bytes; i++) ico += (char)((value >> (8 * i)) & 0xFF); };
        int count = (int)images.size();
        put(0, 2); put(1, 2); put(count, 2);
        start = 6 + 16 * count + note.size();
        unsigned offset = (unsigned)start;
        for (int i = 0; i < count; i++)
        {
            put(sizes[i] & 0xFF, 1); put(sizes[i] & 0xFF, 1); put(0, 2);
            put(1, 2); put(32, 2);
            put((unsigned)images[i].size(), 4); put(offset, 4);
            offset += (unsigned)images[i].size();
        }
        ico += note;
        for (const std::string& image : images) ico += image;
        return ico;
    }

    // Written in place, so the icon keeps its spot on the Desktop. Without its id a folder would lose its
    // contents, so the id is safely on the disk before the pictures are written. It is repeated at the
    // end, where Kento 0.2.2 and older look for it.
    bool WriteIconFile(const std::wstring& file, const std::wstring& id, const std::vector<std::wstring>& items)
    {
        std::vector<Bitmap*> pictures;
        for (size_t i = 0; i < items.size() && i < 9; i++) pictures.push_back(Folders::Picture(items[i], 96));
        std::string note = id.empty() ? "" : Marker + Narrow(id) + "\n";
        size_t start = 0;
        std::string bytes = Icon(pictures, note, start) + note;
        for (Bitmap* picture : pictures) delete picture;

        HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) return false;
        DWORD first = 0, rest = 0, left = (DWORD)(bytes.size() - start);
        bool ok = WriteFile(handle, bytes.data(), (DWORD)start, &first, nullptr) && first == start && FlushFileBuffers(handle) &&
                  WriteFile(handle, bytes.data() + start, left, &rest, nullptr) && rest == left;
        if (ok) SetEndOfFile(handle);
        CloseHandle(handle);
        // Explorer keeps its own copy of the icon until told firmly (as Prysm Folder does).
        for (UINT flags : { (UINT)GIL_PERINSTANCE, 0u })
        {
            int cached = Shell_GetCachedImageIndexW(file.c_str(), 0, flags);
            SHUpdateImageW(file.c_str(), 0, flags, cached >= 0 ? cached : 0);
        }
        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, file.c_str(), nullptr);
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        return ok;
    }

    std::wstring NewId()
    {
        GUID guid = {};
        CoCreateGuid(&guid);
        wchar_t id[17];
        swprintf_s(id, L"%08lx%04x%04x", guid.Data1, guid.Data2, guid.Data3);
        return id;
    }

    unsigned long long Signature(const std::wstring& id, const std::vector<std::wstring>& items)
    {
        std::wstring text = id + L"|" + std::to_wstring(look.grid) + (look.rounded ? L"r" : L"s");
        for (const std::wstring& item : items) text += L"|" + item;
        return std::hash<std::wstring>()(text);
    }

    // ---- Registration --------------------------------------------------------------------------

    void SetText(HKEY root, const std::wstring& key, const wchar_t* name, const std::wstring& value)
    {
        RegSetKeyValueW(root, key.c_str(), name, REG_SZ, value.c_str(), (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    }

    void ShellNew(HKEY root)
    {
        const std::wstring type = std::wstring(L"Software\\Classes\\") + Extension;
        for (const std::wstring& key : { type + L"\\ShellNew", type + L"\\" + ProgId + L"\\ShellNew" })
        {
            SetText(root, key, L"FileName", Template());
            SetText(root, key, L"ItemName", L"New Kento Folder");
            SetText(root, key, L"IconPath", ProgramPath() + L",0");
        }
        SetText(root, type, nullptr, ProgId);
        const std::wstring prog = std::wstring(L"Software\\Classes\\") + ProgId;
        SetText(root, prog, nullptr, L"Kento Folder");
        SetText(root, prog, L"FriendlyTypeName", L"Kento Folder");
        SetText(root, prog, L"NeverShowExt", L"");
        SetText(root, prog + L"\\DefaultIcon", nullptr, L"%1");
        SetText(root, prog + L"\\shell\\open\\command", nullptr, L"\"" + ProgramPath() + L"\" --open-folder \"%1\"");
    }

    // Done at every start, so it follows Kento if its folder moves.
    void Register()
    {
        WriteIconFile(Template(), L"", {});
        ShellNew(HKEY_CURRENT_USER);
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }

    LRESULT CALLBACK ControllerProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
    {
        switch (message)
        {
        case WM_COPYDATA:
        {
            const COPYDATASTRUCT* data = (const COPYDATASTRUCT*)lParam;
            std::wstring* file = new std::wstring((const wchar_t*)data->lpData, data->cbData / sizeof(wchar_t));
            PostMessageW(window, Folders::OpenMessage, 0, (LPARAM)file);
            return TRUE;
        }
        case Folders::OpenMessage:
        {
            std::wstring* file = (std::wstring*)lParam;
            RECT anchor = {};
            if (!Folders::ItemRect(*file, anchor))
            {
                POINT cursor = {};
                GetCursorPos(&cursor);
                anchor = { cursor.x, cursor.y, cursor.x + 1, cursor.y + 1 };
            }
            Folders::Scan();
            if (!Folders::IsOpen(*file)) Folders::Open(*file, anchor, false);
            delete file;
            return 0;
        }
        case Folders::MouseMessage:
        {
            POINT at = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            Folders::Mouse((UINT)wParam, at);
            return 0;
        }
        case Folders::MoveMessage:
        {
            Folders::Move* move = (Folders::Move*)lParam;
            std::wstring id = move->directory.substr(move->directory.find_last_of(L'\\') + 1);
            bool placed = move->before != (size_t)-1;
            std::vector<std::wstring> previous = placed ? Folders::Items(id) : std::vector<std::wstring>();
            Folders::MoveInto(move->directory, move->paths, window);
            if (placed) Folders::Insert(id, previous, move->before);
            delete move;
            Folders::Scan();
            Folders::Refresh();
            return 0;
        }
        case WM_TIMER:
            if (wParam == 1) Folders::Scan();
            else Folders::DragTick();
            return 0;
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

std::wstring Folders::Desktop(bool shared) { return Known(shared ? FOLDERID_PublicDesktop : FOLDERID_Desktop); }

std::wstring Folders::IdOf(const std::wstring& file)
{
    std::string bytes;
    return ReadBytes(file, bytes) ? IdIn(bytes) : L"";
}

std::wstring Folders::NameOf(const std::wstring& file)
{
    std::wstring name = Leaf(file);
    for (const wchar_t* end : { Extension, L".lnk", L".url" })
        if (EndsWith(name, end)) return name.substr(0, name.size() - wcslen(end));
    return name;
}

std::wstring Folders::Store(const std::wstring& id) { return Root() + L"\\" + id; }

std::vector<std::wstring> Folders::Items(const std::wstring& id)
{
    std::vector<std::wstring> items;
    if (id.empty()) return items;
    std::vector<WIN32_FIND_DATAW> found;
    Listing(Store(id), L"*", found);
    std::vector<std::wstring> names;
    for (const WIN32_FIND_DATAW& data : found)
        if (_wcsicmp(data.cFileName, L"desktop.ini") != 0) names.push_back(data.cFileName);
    std::sort(names.begin(), names.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });

    std::vector<std::wstring> order;
    ReadLines(OrderFile(id), order);
    for (const std::wstring& name : order)
    {
        auto at = std::find(names.begin(), names.end(), name);
        if (at == names.end()) continue;
        items.push_back(Store(id) + L"\\" + name);
        names.erase(at);
    }
    for (const std::wstring& name : names) items.push_back(Store(id) + L"\\" + name);
    return items;
}

void Folders::Reorder(const std::wstring& id, const std::wstring& path, size_t before)
{
    std::vector<std::wstring> items = Items(id);
    auto at = std::find(items.begin(), items.end(), path);
    if (at == items.end()) return;
    size_t from = at - items.begin();
    items.erase(at);
    if (before > from) before--;
    items.insert(items.begin() + std::min(before, items.size()), path);
    std::vector<std::wstring> names;
    for (const std::wstring& item : items) names.push_back(Leaf(item));
    CreateDirectoryW((DataFolder() + L"\\folders").c_str(), nullptr);
    WriteLines(OrderFile(id), names);
}

namespace {
    std::vector<std::wstring> Names(const std::wstring& directory)
    {
        std::vector<WIN32_FIND_DATAW> found;
        Listing(directory, L"*", found);
        std::vector<std::wstring> names;
        for (const WIN32_FIND_DATAW& data : found) names.push_back(data.cFileName);
        return names;
    }

    // Whether another program holds it, or anything inside it, so that it cannot be moved.
    bool InUse(const std::wstring& path)
    {
        DWORD kind = GetFileAttributesW(path.c_str());
        if (kind == INVALID_FILE_ATTRIBUTES) return false;
        HANDLE file = CreateFileW(path.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_SHARING_VIOLATION;
        CloseHandle(file);
        if (!(kind & FILE_ATTRIBUTE_DIRECTORY) || (kind & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        for (const std::wstring& name : Names(path))
            if (InUse(path + L"\\" + name)) return true;
        return false;
    }
}

void Folders::Insert(const std::wstring& id, const std::vector<std::wstring>& previous, size_t before)
{
    std::vector<std::wstring> kept, gained;
    for (const std::wstring& item : Items(id))
        (std::find(previous.begin(), previous.end(), item) == previous.end() ? gained : kept).push_back(item);
    if (gained.empty()) return;
    kept.insert(kept.begin() + std::min(before, kept.size()), gained.begin(), gained.end());
    std::vector<std::wstring> names;
    for (const std::wstring& item : kept) names.push_back(Leaf(item));
    CreateDirectoryW((DataFolder() + L"\\folders").c_str(), nullptr);
    WriteLines(OrderFile(id), names);
}

bool Folders::Delete(const std::wstring& file, HWND owner, std::wstring& stuck, bool& restored)
{
    stuck.clear();
    restored = true;
    std::wstring id = IdOf(file);
    if (id.empty()) { stuck = Leaf(file); return false; } // unreadable: what it holds is not known
    std::vector<std::wstring> items = Items(id);
    // Looked at before anything moves, so that the usual reason, an open file, moves nothing at all.
    for (const std::wstring& item : items)
        if (InUse(item)) { stuck = Leaf(item); return false; }

    std::wstring desktop = Desktop(false);
    std::vector<std::pair<std::wstring, std::wstring>> left; // where each one went, and its name here
    for (const std::wstring& item : items)
    {
        std::vector<std::wstring> before = Names(desktop);
        MoveInto(desktop, { item }, owner, true);
        for (const std::wstring& name : Names(desktop))
            if (std::find(before.begin(), before.end(), name) == before.end())
                left.push_back({ desktop + L"\\" + name, Leaf(item) });
        if (Exists(item)) { stuck = Leaf(item); break; }
    }
    if (stuck.empty() && !DeleteFileW(file.c_str())) stuck = Leaf(file);

    if (!stuck.empty())
    {
        // Back they go, under the names they had, so the folder's order still fits.
        for (const auto& gone : left)
        {
            std::wstring back = Store(id) + L"\\" + Leaf(gone.first), was = Store(id) + L"\\" + gone.second;
            MoveInto(Store(id), { gone.first }, owner, true);
            if (back != was) MoveFileW(back.c_str(), was.c_str());
            restored = restored && Exists(was);
        }
        return false;
    }
    // Should this fail, the next looks at the Desktop see to it.
    if (RemoveDirectoryW(Store(id).c_str())) DeleteFileW(OrderFile(id).c_str());
    SHChangeNotify(SHCNE_DELETE, SHCNF_PATHW, file.c_str(), nullptr);
    return true;
}

// A shortcut keeps its ending, which is not shown; a taken name gets a number.
void Folders::Rename(const std::wstring& id, const std::wstring& path, const std::wstring& name)
{
    std::wstring leaf = Leaf(path), stem = name, end;
    if (EndsWith(leaf, L".lnk") || EndsWith(leaf, L".url")) end = leaf.substr(leaf.size() - 4);
    else if (!(GetFileAttributesW(path.c_str()) & FILE_ATTRIBUTE_DIRECTORY))
    {
        size_t dot = name.find_last_of(L'.');
        if (dot != std::wstring::npos && dot > 0) { stem = name.substr(0, dot); end = name.substr(dot); }
    }
    std::wstring target = Store(id) + L"\\" + stem + end;
    for (int i = 2; Exists(target) && _wcsicmp(target.c_str(), path.c_str()) != 0; i++)
        target = Store(id) + L"\\" + stem + L" (" + std::to_wstring(i) + L")" + end;

    std::vector<std::wstring> order; // as it is now, so the new name stays where the old one was
    for (const std::wstring& item : Items(id)) order.push_back(Leaf(item));
    if (!MoveFileW(path.c_str(), target.c_str())) return;
    std::replace(order.begin(), order.end(), leaf, Leaf(target));
    CreateDirectoryW((DataFolder() + L"\\folders").c_str(), nullptr);
    WriteLines(OrderFile(id), order);
}

// Only things from the Desktop, or from another Kento folder: a drag from somewhere else
// should not quietly tuck your files away.
bool Folders::Accepts(const std::vector<std::wstring>& paths)
{
    std::wstring mine = Desktop(false), shared = Desktop(true), root = Root() + L"\\";
    for (const std::wstring& path : paths)
    {
        std::wstring parent = Parent(path);
        bool desktop = _wcsicmp(parent.c_str(), mine.c_str()) == 0 || _wcsicmp(parent.c_str(), shared.c_str()) == 0;
        bool stored = _wcsnicmp(path.c_str(), root.c_str(), root.size()) == 0;
        if ((!desktop && !stored) || EndsWith(path, Extension) || EndsWith(path, L".appfolder") ||
            _wcsicmp(Leaf(path).c_str(), L"desktop.ini") == 0) return false;
    }
    return !paths.empty();
}

void Folders::MoveInto(const std::wstring& directory, const std::vector<std::wstring>& paths, HWND owner, bool quiet)
{
    SHCreateDirectoryExW(nullptr, directory.c_str(), nullptr);
    IFileOperation* operation = nullptr;
    IShellItem* target = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation))) &&
        SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_PPV_ARGS(&target))))
    {
        operation->SetOwnerWindow(owner);
        // A name already taken gets a number; Windows asks first where it needs permission.
        operation->SetOperationFlags(FOF_NOCONFIRMATION | FOF_RENAMEONCOLLISION | FOF_NOCONFIRMMKDIR |
                                     (quiet ? FOF_SILENT | FOF_NOERRORUI : FOFX_SHOWELEVATIONPROMPT));
        for (const std::wstring& path : paths)
        {
            if (_wcsicmp(Parent(path).c_str(), directory.c_str()) == 0) continue;
            IShellItem* item = nullptr;
            if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item)))) continue;
            operation->MoveItem(item, target, nullptr, nullptr);
            item->Release();
        }
        operation->PerformOperations();
        // The Desktop does not always notice on its own, least of all one kept in OneDrive.
        for (const std::wstring& path : paths)
            SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, Parent(path).c_str(), nullptr);
        SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW, directory.c_str(), nullptr);
    }
    if (target) target->Release();
    if (operation) operation->Release();
}

Bitmap* Folders::Picture(const std::wstring& path, int size)
{
    IShellItemImageFactory* factory = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory)))) return nullptr;
    HBITMAP handle = nullptr;
    HRESULT result = factory->GetImage(SIZE{ size, size }, SIIGBF_BIGGERSIZEOK | SIIGBF_ICONONLY, &handle);
    factory->Release();
    if (FAILED(result)) return nullptr;

    Bitmap* picture = nullptr;
    BITMAP info = {};
    GetObjectW(handle, sizeof info, &info);
    int width = info.bmWidth, height = abs(info.bmHeight);
    if (width > 0 && height > 0)
    {
        BITMAPINFO wanted = {};
        wanted.bmiHeader = { sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB };
        std::vector<BYTE> pixels((size_t)width * height * 4);
        HDC screen = GetDC(nullptr);
        GetDIBits(screen, handle, 0, height, pixels.data(), &wanted, DIB_RGB_COLORS);
        ReleaseDC(nullptr, screen);
        bool anyAlpha = false;
        for (size_t i = 3; i < pixels.size(); i += 4) anyAlpha = anyAlpha || pixels[i] != 0;
        if (!anyAlpha) for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
        // Some icons come with plain alpha rather than premultiplied; read wrongly they turn to noise.
        bool premultiplied = true;
        for (size_t i = 0; i < pixels.size(); i += 4)
            premultiplied = premultiplied && pixels[i] <= pixels[i + 3] && pixels[i + 1] <= pixels[i + 3] && pixels[i + 2] <= pixels[i + 3];
        PixelFormat format = premultiplied ? PixelFormat32bppPARGB : PixelFormat32bppARGB;

        picture = new Bitmap(width, height, format);
        BitmapData data;
        Rect all(0, 0, width, height);
        if (picture->LockBits(&all, ImageLockModeWrite, format, &data) == Ok)
        {
            for (int y = 0; y < height; y++)
                memcpy((BYTE*)data.Scan0 + (size_t)y * data.Stride, pixels.data() + (size_t)y * width * 4, (size_t)width * 4);
            picture->UnlockBits(&data);
        }
    }
    DeleteObject(handle);
    return picture;
}

void Folders::Scan()
{
    std::vector<std::wstring> present;
    std::map<std::wstring, unsigned long long> now; // replaces drawn, so files that are gone are forgotten
    bool sure = true; // false when something could not be read, so nothing counts as deleted
    for (bool shared : { false, true })
    {
        std::wstring desktop = Desktop(shared);
        std::vector<WIN32_FIND_DATAW> found;
        if (desktop.empty() || !Listing(desktop, (std::wstring(L"*") + Extension).c_str(), found)) { sure = false; continue; }
        for (const WIN32_FIND_DATAW& data : found)
        {
            std::wstring file = desktop + L"\\" + data.cFileName;
            std::string bytes;
            if (!ReadBytes(file, bytes)) { sure = false; continue; }
            std::wstring id = IdIn(bytes);
            bool fresh = id.empty();
            if (fresh) id = NewId(); // made by New > Kento Folder, which copies an empty one
            std::vector<std::wstring> items = Items(id);
            unsigned long long signature = Signature(id, items);
            auto before = drawn.find(file);
            bool same = !fresh && before != drawn.end() && before->second == signature;
            if (same || WriteIconFile(file, id, items)) now[file] = signature;
            present.push_back(id);
        }
    }
    if (!sure)
    {
        for (const auto& icon : now) drawn[icon.first] = icon.second;
        return;
    }
    drawn = now;

    std::vector<WIN32_FIND_DATAW> stores;
    if (!Listing(Root(), L"*", stores)) return;
    for (const WIN32_FIND_DATAW& data : stores)
    {
        std::wstring id = data.cFileName;
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || id.size() != 16) continue;
        if (std::find(present.begin(), present.end(), id) != present.end())
        {
            missing.erase(id);
            retries.erase(id);
            continue;
        }
        // Seen gone twice, so a rename or a save in progress is not mistaken for deletion.
        if (++missing[id] < 2) continue;
        auto retry = retries.find(id);
        if (retry != retries.end() && GetTickCount64() < retry->second.at) continue;
        std::vector<std::wstring> items = Items(id);
        // Nobody asked for this just now, so Windows' messages are kept away.
        if (!items.empty()) MoveInto(Desktop(false), items, controller, true);
        if (RemoveDirectoryW(Store(id).c_str())) // only ever succeeds when empty
        {
            DeleteFileW(OrderFile(id).c_str());
            missing.erase(id);
            retries.erase(id);
            continue;
        }
        ULONGLONG wait = retry == retries.end() ? FirstWait : std::min(LongestWait, retry->second.wait * 2);
        retries[id] = { GetTickCount64() + wait, wait };
    }
}

HWND Folders::Controller() { return controller; }

Folders::Look Folders::Settings() { return look; }

void Folders::Change(const Look& changed)
{
    look = changed;
    WriteLines(SettingsFile(), { std::wstring(L"animate\t") + (look.animate ? L"1" : L"0"), L"grid\t" + std::to_wstring(look.grid),
                                 std::wstring(L"rounded\t") + (look.rounded ? L"1" : L"0") });
    WriteIconFile(Template(), L"", {});
    Scan();
}

void Folders::NewFolder()
{
    std::wstring base = Desktop(false) + L"\\New Kento Folder", file = base + Extension;
    for (int i = 2; Exists(file); i++) file = base + L" (" + std::to_wstring(i) + L")" + Extension;
    if (WriteIconFile(file, NewId(), {})) SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW, file.c_str(), nullptr);
}

bool Folders::MenuRegistered()
{
    wchar_t value[MAX_PATH] = L"";
    DWORD size = sizeof value;
    std::wstring key = std::wstring(L"Software\\Classes\\") + Extension + L"\\ShellNew";
    return RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"FileName", RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS &&
           _wcsicmp(value, Template().c_str()) == 0;
}

// Windows 11's right-click > New only lists types registered for the whole computer.
void Folders::RegisterMenu()
{
    HKEY probe = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Classes", 0, KEY_WRITE, &probe) == ERROR_SUCCESS)
    {
        RegCloseKey(probe);
        ShellNew(HKEY_LOCAL_MACHINE);
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Discardable\\PostSetup\\ShellNew");
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }
    else ShellExecuteW(nullptr, L"runas", ProgramPath().c_str(), L"--register-menu", nullptr, SW_SHOWNORMAL);
}

bool Folders::Forward(const std::wstring& file)
{
    HWND running = FindWindowW(L"Kento.Folders", nullptr);
    if (!running) return false;
    DWORD process = 0;
    GetWindowThreadProcessId(running, &process);
    AllowSetForegroundWindow(process);
    COPYDATASTRUCT data = { 1, (DWORD)(file.size() * sizeof(wchar_t)), (void*)file.c_str() };
    return SendMessageW(running, WM_COPYDATA, 0, (LPARAM)&data) != 0;
}

void Folders::Start()
{
    std::vector<std::wstring> lines;
    ReadLines(SettingsFile(), lines);
    for (const std::wstring& line : lines)
    {
        size_t tab = line.find(L'\t');
        if (tab == std::wstring::npos) continue;
        std::wstring name = line.substr(0, tab), value = line.substr(tab + 1);
        if (name == L"animate") look.animate = value != L"0";
        if (name == L"grid") look.grid = value == L"3" ? 3 : 2;
        if (name == L"rounded") look.rounded = value != L"0";
    }

    WNDCLASSW kind = {};
    kind.lpfnWndProc = ControllerProc;
    kind.hInstance = GetModuleHandleW(nullptr);
    kind.lpszClassName = L"Kento.Folders";
    RegisterClassW(&kind);
    controller = CreateWindowExW(0, kind.lpszClassName, L"", 0, 0, 0, 0, 0, nullptr, nullptr, kind.hInstance, nullptr);

    EnsureDataFolder();
    Register();
    Scan();
    SetTimer(controller, 1, 2000, nullptr);
    WatchMouse(controller);
}
