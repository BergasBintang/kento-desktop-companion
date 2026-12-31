// The folders move people's real files, so every test ends by checking that each file still exists
// with its contents unchanged. The Desktop here is a folder of our own.
// Folders::Start is never called: it writes to the registry.
#include "harness.h"
#include <shlobj.h>
#include <shlwapi.h>

namespace Fake {
    std::wstring desktop, shared, profile;
    bool unreadable = false;            // the Desktop cannot be read
    long long budget = -1;              // bytes that can still be written before the "power cut"; -1 is no limit
    bool cut = false;
    ULONGLONG clock = 1000000;
    int moves = 0;                      // times files were asked to be moved

    HRESULT KnownFolder(REFKNOWNFOLDERID id, DWORD, HANDLE, PWSTR* path)
    {
        *path = nullptr;
        const std::wstring* found = id == FOLDERID_Desktop ? &desktop : id == FOLDERID_PublicDesktop ? &shared
                                  : id == FOLDERID_Profile ? &profile : nullptr;
        if (!found) { printf("STOPPED: an unexpected Windows folder was asked for\n"); TerminateProcess(GetCurrentProcess(), 2); }
        Test::Inside(*found);
        if (unreadable && id == FOLDERID_Desktop) return SHStrDupW((*found + L"-not-there").c_str(), path);
        return SHStrDupW(found->c_str(), path);
    }

    BOOL Write(HANDLE file, const void* bytes, DWORD size, DWORD* written, OVERLAPPED* overlapped)
    {
        if (cut) return FALSE;
        if (budget >= 0 && size > budget)
        {
            WriteFile(file, bytes, (DWORD)budget, written, overlapped);
            cut = true;
            return FALSE;
        }
        if (budget >= 0) budget -= size;
        return WriteFile(file, bytes, size, written, overlapped);
    }

    BOOL Shorten(HANDLE file) { return cut ? FALSE : SetEndOfFile(file); }

    int MakeDirectory(HWND window, const wchar_t* path, const SECURITY_ATTRIBUTES* rights)
    {
        Test::Inside(path);
        moves++;
        return SHCreateDirectoryExW(window, path, rights);
    }

    ULONGLONG Clock() { return clock; }
}

#define SHGetKnownFolderPath Fake::KnownFolder
#define WriteFile Fake::Write
#define SetEndOfFile Fake::Shorten
#define SHCreateDirectoryExW Fake::MakeDirectory
#define GetTickCount64 Fake::Clock
#include "../src/folders.cpp"
#undef SHGetKnownFolderPath
#undef WriteFile
#undef SetEndOfFile
#undef SHCreateDirectoryExW
#undef GetTickCount64

namespace {
    // ---- Windows' own dialogs: counted, and closed so that the tests cannot hang ----

    std::atomic<int> dialogs{ 0 };
    std::atomic<bool> done{ false };
    std::map<HWND, ULONGLONG> open;     // since when; a progress window that soon goes by itself is no dialog

    BOOL CALLBACK CloseDialog(HWND window, LPARAM)
    {
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        if (process != GetCurrentProcessId() || !IsWindowVisible(window)) return TRUE;
        ULONGLONG now = GetTickCount64();
        if (!open.count(window)) open[window] = now;
        if (now - open[window] < 8000) return TRUE;
        wchar_t kind[64] = L"", title[128] = L"";
        GetClassNameW(window, kind, 64);
        GetWindowTextW(window, title, 128);
        printf("    a window was open too long and is closed: %ls, \"%ls\"\n", kind, title);
        dialogs++;
        open.erase(window);
        PostMessageW(window, WM_COMMAND, IDCANCEL, 0);
        PostMessageW(window, WM_CLOSE, 0, 0);
        return TRUE;
    }

    // ---- A small world ----

    std::map<std::string, int> kept;    // the contents of every file made, which must all still be there

    void New(const std::wstring& base = L"")
    {
        Test::Begin(base);
        Fake::desktop = Test::sandbox + L"\\Desktop";
        Fake::shared = Test::sandbox + L"\\Public";
        Fake::profile = Test::sandbox + L"\\Profile";
        for (const std::wstring& path : { Fake::desktop, Fake::shared, Fake::profile }) CreateDirectoryW(path.c_str(), nullptr);
        Fake::unreadable = Fake::cut = false;
        Fake::budget = -1;
        Fake::moves = 0;
        dialogs = 0;
        kept.clear();
        drawn.clear();
        missing.clear();
        retries.clear();
        Fake::clock += 24 * 60 * 60 * 1000; // whatever an earlier test was waiting for is over
        Test::Inside(Folders::Desktop(false));
        Test::Inside(Folders::Store(L"x"));
    }

    std::wstring File(const std::wstring& path)
    {
        static int number = 0;
        std::string contents = "file number " + std::to_string(++number) + std::string(100, 'x');
        CHECK(Test::Put(path, contents));
        kept[contents]++;
        return path;
    }

    std::wstring MakeFolder(const wchar_t* name)
    {
        std::wstring file = Fake::desktop + L"\\" + name + L".kfolder";
        CHECK(WriteIconFile(file, NewId(), {}));
        Folders::Scan();
        CHECK(!Folders::IdOf(file).empty());
        return file;
    }

    // Every file made, wherever it is now, and nothing twice.
    bool AllThere()
    {
        std::map<std::string, int> found;
        for (const std::wstring& root : { Fake::desktop, Fake::shared, Fake::profile })
            for (const auto& entry : std::filesystem::recursive_directory_iterator(root))
                if (entry.is_regular_file() && entry.path().extension() != L".kfolder" && entry.path().filename() != L"desktop.ini")
                    found[Test::Bytes(entry.path().wstring())]++;
        return found == kept;
    }

    size_t OnDesktop()
    {
        size_t count = 0;
        for (const auto& entry : std::filesystem::directory_iterator(Fake::desktop)) count += entry.path().extension() != L".kfolder";
        return count;
    }

    void ScanSoon(int times) { for (int i = 0; i < times; i++) { Fake::clock += 2000; Folders::Scan(); } }

    HANDLE Busy(const std::wstring& path) // open in another program, which lets nobody move it
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(file != INVALID_HANDLE_VALUE);
        return file;
    }

    // ---- Tests ----

    void InAndOut()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        std::wstring a = File(Fake::desktop + L"\\a.txt"), b = File(Fake::shared + L"\\b.txt");
        CHECK(Folders::Accepts({ a, b }));
        CHECK(!Folders::Accepts({ folder }));
        CHECK(!Folders::Accepts({ Fake::profile + L"\\else.txt" }));
        Folders::MoveInto(Folders::Store(id), { a, b }, nullptr);
        CHECK(Folders::Items(id).size() == 2);
        CHECK(!Exists(a) && !Exists(b));
        CHECK(AllThere());
        Folders::MoveInto(Folders::Desktop(false), { Folders::Store(id) + L"\\a.txt" }, nullptr);
        CHECK(Exists(a));
        CHECK(Folders::Items(id).size() == 1);
        CHECK(AllThere());
        ScanSoon(3);
        CHECK(Folders::Items(id).size() == 1);
        CHECK(AllThere());
        Test::End();
    }

    void Renaming()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        for (const wchar_t* name : { L"a.txt", L"b.txt", L"c.lnk" })
            Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\" + name) }, nullptr);
        Folders::Reorder(id, Folders::Store(id) + L"\\c.lnk", 0);
        Folders::Rename(id, Folders::Store(id) + L"\\a.txt", L"b.txt");         // taken
        std::vector<std::wstring> items = Folders::Items(id);
        CHECK(items.size() == 3);
        CHECK(items.size() == 3 && Leaf(items[0]) == L"c.lnk" && Leaf(items[1]) == L"b (2).txt" && Leaf(items[2]) == L"b.txt");
        Folders::Rename(id, Folders::Store(id) + L"\\c.lnk", L"see");           // keeps its ending
        CHECK(Exists(Folders::Store(id) + L"\\see.lnk"));
        CHECK(AllThere());

        // The folder itself, between two looks at the Desktop.
        std::wstring renamed = Fake::desktop + L"\\Two.kfolder";
        ScanSoon(1);
        CHECK(MoveFileW(folder.c_str(), renamed.c_str()));
        ScanSoon(4);
        CHECK(Folders::IdOf(renamed) == id);
        CHECK(Folders::NameOf(renamed) == L"Two");
        CHECK(Folders::Items(id).size() == 3);
        CHECK(OnDesktop() == 0);
        CHECK(AllThere());
        Test::End();
    }

    void Deleting()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        CreateDirectoryW((Fake::desktop + L"\\inner").c_str(), nullptr);
        File(Fake::desktop + L"\\inner\\deep.txt");
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt"), Fake::desktop + L"\\inner" }, nullptr);
        Folders::Reorder(id, Folders::Store(id) + L"\\inner", 0);
        CHECK(Exists(OrderFile(id)));
        File(Fake::desktop + L"\\a.txt"); // the name is taken when it comes back
        DeleteFileW(folder.c_str());
        ScanSoon(1);
        CHECK(Folders::Items(id).size() == 2); // seen gone once is not enough
        ScanSoon(1);
        CHECK(!Exists(Folders::Store(id)));
        CHECK(!Exists(OrderFile(id)));
        CHECK(OnDesktop() == 3);
        CHECK(Exists(Fake::desktop + L"\\inner\\deep.txt"));
        CHECK(AllThere());
        Test::End();
    }

    void DeletingFromInside()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt"), File(Fake::desktop + L"\\b.txt") }, nullptr);
        Folders::Reorder(id, Folders::Store(id) + L"\\b.txt", 0);
        File(Fake::desktop + L"\\a.txt"); // the name is taken when it comes back
        std::wstring stuck;
        bool restored = false;
        CHECK(Folders::Delete(folder, nullptr, stuck, restored));
        CHECK(!Exists(folder));
        CHECK(!Exists(Folders::Store(id)));
        CHECK(!Exists(OrderFile(id)));
        CHECK(OnDesktop() == 3);
        CHECK(AllThere());
        std::wstring empty = MakeFolder(L"Two");
        CHECK(Folders::Delete(empty, nullptr, stuck, restored));
        CHECK(!Exists(empty));
        Test::End();
    }

    // All or nothing: one thing that cannot leave keeps everything in the folder, in its order.
    void DeletingWithABusyFile()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        CreateDirectoryW((Fake::desktop + L"\\inner").c_str(), nullptr);
        File(Fake::desktop + L"\\inner\\busy.txt");
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt"), Fake::desktop + L"\\inner",
                                                File(Fake::desktop + L"\\z.txt") }, nullptr);
        Folders::Reorder(id, Folders::Store(id) + L"\\z.txt", 0);
        File(Fake::desktop + L"\\a.txt"); // so that one leaving would be renamed
        std::vector<std::wstring> before = Folders::Items(id);
        std::wstring stuck;
        bool restored = false;
        for (const wchar_t* held : { L"\\a.txt", L"\\inner\\busy.txt" })
        {
            HANDLE busy = Busy(Folders::Store(id) + held);
            Fake::moves = 0;
            dialogs = 0;
            CHECK(!Folders::Delete(folder, nullptr, stuck, restored));
            CHECK(Fake::moves == 0 && dialogs == 0 && restored);
            CHECK(Exists(folder) && Folders::Items(id) == before);
            CHECK(OnDesktop() == 1);
            CHECK(AllThere());
            CloseHandle(busy);
        }
        CHECK(stuck == L"inner");

        // Something that only shows once the move is tried: the ones already out come back.
        HANDLE held = CreateFileW((Folders::Store(id) + L"\\inner\\busy.txt").c_str(), GENERIC_READ,
                                  FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(!Folders::Delete(folder, nullptr, stuck, restored));
        CHECK(stuck == L"inner" && restored);
        CHECK(Exists(folder) && Folders::Items(id) == before);
        CHECK(OnDesktop() == 1);
        CHECK(AllThere());
        CloseHandle(held);
        CHECK(Folders::Delete(folder, nullptr, stuck, restored));
        CHECK(AllThere());
        Test::End();
    }

    void PlacingNewcomers()
    {
        New();
        std::wstring id = Folders::IdOf(MakeFolder(L"One"));
        for (const wchar_t* name : { L"a.txt", L"b.txt", L"c.txt" })
            Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\" + name) }, nullptr);
        std::vector<std::wstring> previous = Folders::Items(id);
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\z.txt") }, nullptr);
        Folders::Insert(id, previous, 1);
        std::vector<std::wstring> items = Folders::Items(id);
        CHECK(items.size() == 4 && Leaf(items[0]) == L"a.txt" && Leaf(items[1]) == L"z.txt" && Leaf(items[3]) == L"c.txt");
        CHECK(AllThere());
        Test::End();
    }

    void SameNames()
    {
        New();
        std::wstring id = Folders::IdOf(MakeFolder(L"One"));
        for (int i = 0; i < 3; i++) Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\same.txt") }, nullptr);
        CHECK(Folders::Items(id).size() == 3);
        CHECK(AllThere());
        Test::End();
    }

    void BusyFile()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        CreateDirectoryW((Fake::desktop + L"\\inner").c_str(), nullptr);
        File(Fake::desktop + L"\\inner\\free.txt");
        File(Fake::desktop + L"\\inner\\busy.txt");
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt"), File(Fake::desktop + L"\\b.txt"),
                                                File(Fake::desktop + L"\\c.txt"), Fake::desktop + L"\\inner" }, nullptr);
        Folders::Reorder(id, Folders::Store(id) + L"\\c.txt", 0);
        HANDLE one = Busy(Folders::Store(id) + L"\\b.txt"), two = Busy(Folders::Store(id) + L"\\inner\\busy.txt");
        DeleteFileW(folder.c_str());
        Fake::moves = 0;
        dialogs = 0;
        ScanSoon(60); // two minutes
        CHECK(dialogs == 0);
        CHECK(Fake::moves >= 2 && Fake::moves <= 8);
        CHECK(Exists(Fake::desktop + L"\\a.txt") && Exists(Fake::desktop + L"\\c.txt")); // the others did come back
        CHECK(Exists(Folders::Store(id) + L"\\b.txt"));
        CHECK(Exists(OrderFile(id)));
        CHECK(!Exists(Fake::desktop + L"\\inner (2)"));
        CHECK(AllThere());
        CloseHandle(one);
        CloseHandle(two);
        ScanSoon(600);
        CHECK(!Exists(Folders::Store(id)));
        CHECK(!Exists(OrderFile(id)));
        CHECK(Exists(Fake::desktop + L"\\b.txt") && Exists(Fake::desktop + L"\\inner\\busy.txt") && Exists(Fake::desktop + L"\\inner\\free.txt"));
        CHECK(AllThere());
        Test::End();
    }

    // The folder comes back (from the Recycle Bin, say) while a file is still waiting to be moved.
    void Restored()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt") }, nullptr);
        ScanSoon(1);
        HANDLE busy = Busy(Folders::Store(id) + L"\\a.txt");
        std::string saved = Test::Bytes(folder);
        DeleteFileW(folder.c_str());
        ScanSoon(3);
        CHECK(Test::Put(folder, saved));
        CloseHandle(busy);
        ScanSoon(300);
        CHECK(Folders::Items(id).size() == 1);
        CHECK(OnDesktop() == 0);
        CHECK(AllThere());
        Test::End();
    }

    // Cut off after any number of bytes, whatever was in the file before.
    void CutOffIcon()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        std::string before = Test::Bytes(folder);
        std::vector<std::wstring> items;
        for (int i = 0; i < 4; i++) items.push_back(File(Fake::desktop + L"\\f" + std::to_wstring(i) + L".txt"));
        Folders::MoveInto(Folders::Store(id), items, nullptr);
        items = Folders::Items(id);
        CHECK(WriteIconFile(folder, id, items));
        std::string big = Test::Bytes(folder);
        CHECK(big.size() != before.size());

        std::vector<std::pair<const std::string*, std::vector<std::wstring>>> ways = { { &before, items }, { &big, {} } };
        for (auto& way : ways)
        {
            size_t whole = way.first == &before ? big.size() : before.size();
            int lost = 0;
            for (size_t at = 0; at < whole; at += at < 200 || at + 60 > whole ? 1 : 211)
            {
                CHECK(Test::Put(folder, *way.first));
                Fake::budget = (long long)at;
                Fake::cut = false;
                WriteIconFile(folder, id, way.second);
                lost += Folders::IdOf(folder) != id;
            }
            Fake::budget = -1;
            Fake::cut = false;
            CHECK(lost == 0);
        }

        // The worst case for real: cut off inside the id at the end, then Kento starts again.
        CHECK(Test::Put(folder, before));
        Fake::budget = (long long)big.size() - 8;
        WriteIconFile(folder, id, items);
        Fake::budget = -1;
        Fake::cut = false;
        drawn.clear();
        missing.clear();
        ScanSoon(4);
        CHECK(Folders::IdOf(folder) == id);
        CHECK(Folders::Items(id).size() == 4);
        CHECK(OnDesktop() == 0);
        CHECK(Test::Bytes(folder) == big); // and the picture is whole again
        CHECK(AllThere());
        Test::End();
    }

    // What older versions wrote has the id only at the end, which they also look for.
    void OlderFolders()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        std::string tail = Marker + Narrow(id) + "\n", bytes = Test::Bytes(folder);
        CHECK(bytes.size() > tail.size() && bytes.compare(bytes.size() - tail.size(), tail.size(), tail) == 0);
        CHECK(IdIn("anything at all" + tail) == id);
        CHECK(IdIn("anything at all").empty());
        CHECK(IdIn("x\nKENTOFOLDER id=12").empty());
        // Still a picture Windows can read.
        for (int size : { 16, 48, 256 })
        {
            HANDLE icon = LoadImageW(nullptr, folder.c_str(), IMAGE_ICON, size, size, LR_LOADFROMFILE);
            CHECK(icon != nullptr);
            if (icon) DestroyIcon((HICON)icon);
        }
        Test::End();
    }

    void CopiedFolder()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder), copy = Fake::desktop + L"\\One - Copy.kfolder";
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt") }, nullptr);
        CHECK(CopyFileW(folder.c_str(), copy.c_str(), TRUE));
        ScanSoon(2);
        unsigned long long one = LastWrite(folder), two = LastWrite(copy);
        Sleep(50);
        ScanSoon(3);
        CHECK(LastWrite(folder) == one);    // not drawn again and again
        CHECK(LastWrite(copy) == two);
        DeleteFileW(folder.c_str());
        ScanSoon(4);
        CHECK(Folders::Items(id).size() == 1); // the copy still holds it
        CHECK(AllThere());
        Test::End();
    }

    void UnreadableDesktop()
    {
        New();
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt") }, nullptr);
        Fake::unreadable = true;
        ScanSoon(10);
        CHECK(Folders::Items(id).size() == 1);
        Fake::unreadable = false;
        // The folder's file is held by something that lets nobody read it.
        HANDLE held = CreateFileW(folder.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        ScanSoon(10);
        CloseHandle(held);
        CHECK(Folders::Items(id).size() == 1);
        CHECK(OnDesktop() == 0);
        CHECK(AllThere());
        Test::End();
    }

    // Leaves less than a block free.
    void Fill(const std::wstring& path)
    {
        Test::Inside(path);
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        CHECK(file != INVALID_HANDLE_VALUE);
        std::string block(65536, 'f');
        for (DWORD size = 65536; size >= 512; size /= 2)
        {
            DWORD written = 0;
            while (WriteFile(file, block.data(), size, &written, nullptr) && written == size) {}
        }
        CloseHandle(file);
        ULARGE_INTEGER room = {};
        CHECK(GetDiskFreeSpaceExW(Parent(path).c_str(), &room, nullptr, nullptr) && room.QuadPart < 65536);
    }

    // Needs a small disk of its own, made on the build machine.
    void FullDisk()
    {
        std::wstring disk = Test::SmallDisk();
        if (disk.empty()) return;

        // Everything on the full disk: the icon cannot be drawn, and the folder keeps its id and its contents.
        New(disk);
        std::wstring folder = MakeFolder(L"One"), id = Folders::IdOf(folder);
        Folders::MoveInto(Folders::Store(id), { File(Fake::desktop + L"\\a.txt") }, nullptr);
        std::wstring filler = Test::sandbox + L"\\filler.bin";
        Fill(filler);
        ScanSoon(5);
        CHECK(Folders::IdOf(folder) == id);
        CHECK(Folders::Items(id).size() == 1);
        CHECK(OnDesktop() == 0);
        CHECK(AllThere());
        DeleteFileW(filler.c_str());
        ScanSoon(3);
        CHECK(Folders::IdOf(folder) == id);
        CHECK(Folders::Items(id).size() == 1);
        CHECK(AllThere());
        Test::End();

        // Only the Desktop on the full disk: what cannot come back stays where it was until there is room.
        New();
        Test::second = disk + L"\\kento-test-second";
        CreateDirectoryW(Test::second.c_str(), nullptr);
        folder = MakeFolder(L"Two");
        id = Folders::IdOf(folder);
        std::wstring big = Fake::desktop + L"\\big.bin";
        std::string contents(3 * 1024 * 1024, 'b');
        CHECK(Test::Put(big, contents));
        kept[contents]++;
        Folders::MoveInto(Folders::Store(id), { big }, nullptr);
        Fake::desktop = Test::second + L"\\Desktop";    // without the folder's file, so it counts as deleted
        CreateDirectoryW(Fake::desktop.c_str(), nullptr);
        filler = Test::second + L"\\filler.bin";
        Fill(filler);
        dialogs = 0;
        ScanSoon(20);
        CHECK(dialogs == 0);
        CHECK(Test::Bytes(Folders::Store(id) + L"\\big.bin") == contents);
        CHECK(AllThere());
        DeleteFileW(filler.c_str());
        ScanSoon(600);
        CHECK(Test::Bytes(Fake::desktop + L"\\big.bin") == contents);
        CHECK(!Exists(Folders::Store(id)));
        CHECK(AllThere());
        Test::End();
    }
}

int main()
{
    if (FAILED(OleInitialize(nullptr))) return 2;
    GdiplusStartupInput startup;
    ULONG_PTR gdiplus = 0;
    GdiplusStartup(&gdiplus, &startup, nullptr);
    std::thread watcher([] { while (!done) { EnumWindows(CloseDialog, 0); Sleep(30); } });

    Test::Run("putting in and taking out", InAndOut);
    Test::Run("renaming", Renaming);
    Test::Run("deleting a folder", Deleting);
    Test::Run("deleting a folder from inside it", DeletingFromInside);
    Test::Run("deleting a folder with a file in use", DeletingWithABusyFile);
    Test::Run("where new things go", PlacingNewcomers);
    Test::Run("same names", SameNames);
    Test::Run("a file open in another program", BusyFile);
    Test::Run("a deleted folder that comes back", Restored);
    Test::Run("an icon write that is cut off", CutOffIcon);
    Test::Run("folders from older versions", OlderFolders);
    Test::Run("a copied folder", CopiedFolder);
    Test::Run("a Desktop that cannot be read", UnreadableDesktop);
    Test::Run("a full disk", FullDisk);
    done = true;
    watcher.join();
    return Test::Result("folders");
}
