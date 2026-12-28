// Who gets which tabs, and that a tab that is off asks nothing of the internet. No request ever leaves
// here: opening a connection is counted and then refused.
#include "harness.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winhttp.h>
#include "../src/system.h"

namespace Fake {
    std::atomic<int> asked{ 0 };
    HINTERNET Open(const wchar_t*, DWORD, const wchar_t*, const wchar_t*, DWORD) { asked++; return nullptr; }
    bool Network() { return true; }
}
#define WinHttpOpen Fake::Open
#define NetworkAvailable Fake::Network
#include "../src/sites.cpp"
#include "../src/football.cpp"
#undef WinHttpOpen
#undef NetworkAvailable
#include "../src/tabs.h"

namespace {
    void Lines(const wchar_t* name, const std::vector<std::wstring>& lines) { CHECK(WriteLines(DataFolder() + L"\\" + name, lines)); }
    void Fresh() { for (const wchar_t* name : { L"tabs.txt", L"football.txt", L"sites.txt" }) DeleteFileW((DataFolder() + L"\\" + name).c_str()); }

    void WhoGetsWhat()
    {
        Fresh();
        Tabs::Load();
        CHECK(!Tabs::Football() && !Tabs::Sites());             // somebody new
        CHECK(!Exists(DataFolder() + L"\\sites.txt"));

        Fresh();
        Lines(L"football.txt", { L"eng.1", L"", L"", L"1" });
        Lines(L"sites.txt", { L"example https://example.com" });
        Tabs::Load();
        CHECK(!Tabs::Football() && !Tabs::Sites());             // had them, never used them

        Fresh();
        Lines(L"football.txt", { L"eng.1", L"359", L"Arsenal", L"1" });
        Lines(L"sites.txt", { L"example https://example.com", L"mine https://example.org" });
        Tabs::Load();
        CHECK(Tabs::Football() && Tabs::Sites());
        Tabs::SetFootball(false);
        Tabs::Load();
        CHECK(!Tabs::Football() && Tabs::Sites());              // a choice made is kept
        DeleteFileW((DataFolder() + L"\\sites.txt").c_str());
        Tabs::Load();
        CHECK(Tabs::Sites());
    }

    void Ordering()
    {
        const std::vector<int> usual = { 0, 1, 2, 3, 4 };
        Fresh();
        Tabs::Load();
        CHECK(Tabs::Order() == usual);
        Tabs::Move(4, -1);
        Tabs::Move(4, -1);
        Tabs::Move(0, -1);                                      // already first
        Tabs::Move(3, 1);                                       // already last
        CHECK((Tabs::Order() == std::vector<int>{ 0, 1, 4, 2, 3 }));
        Tabs::Load();
        CHECK((Tabs::Order() == std::vector<int>{ 0, 1, 4, 2, 3 }));
        // A file from before there was an order, and ones that were damaged.
        Lines(L"tabs.txt", { L"football\t1", L"sites\t0" });
        Tabs::Load();
        CHECK(Tabs::Order() == usual && Tabs::Football() && !Tabs::Sites());
        Lines(L"tabs.txt", { L"order\tmusic music nonsense  claude" });
        Tabs::Load();
        CHECK((Tabs::Order() == std::vector<int>{ 3, 1, 0, 2, 4 }));
        Lines(L"tabs.txt", { L"order\t" });
        Tabs::Load();
        CHECK(Tabs::Order() == usual);
    }

    void OffAsksNothing()
    {
        Fresh();
        Lines(L"football.txt", { L"eng.1", L"359", L"Arsenal", L"1" });
        Lines(L"sites.txt", { L"mine https://example.org" });
        static SitePulse pulse;
        pulse.Start(false);
        Football::Start(false);
        Football::Teams(0);                                     // even when something asks for the clubs
        Sleep(5000);
        CHECK(Fake::asked == 0);

        pulse.SetOn(true);
        Sleep(1000);
        CHECK(Fake::asked == 1);
        pulse.SetOn(false);
        CHECK(!pulse.AnyDown());
        Fake::asked = 0;
        Football::SetOn(true);
        Sleep(1000);
        CHECK(Fake::asked > 0);
        Football::SetOn(false);
        Sleep(500);
        Fake::asked = 0;
        Football::Teams(3);
        Sleep(4000);
        CHECK(Fake::asked == 0);
        News item;
        CHECK(!pulse.TakeNews(item) && !Football::TakeNews(item));
    }
}

int main()
{
    Test::Begin();
    Test::Run("who gets which tabs", WhoGetsWhat);
    Test::Run("the order", Ordering);
    Test::Run("a tab that is off", OffAsksNothing);
    Test::End();
    int result = Test::Result("tabs");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), result); // the two threads never end
}
