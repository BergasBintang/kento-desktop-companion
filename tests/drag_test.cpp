// Dragging the island's tabs, by sending it the messages a mouse sends. The window is never shown.
#include "harness.h"
#include "../src/island.h"
#include "../src/tabs.h"
#include <ole2.h>

struct IslandTest
{
    Island& island = *new Island;   // lives until the program ends, as in Kento
    using Tab = Island::Tab;

    IslandTest()
    {
        island.scale = 1.5f;
        island.window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP, 0, 0,
                                        (int)(420 * 1.5f), (int)(286 * 1.5f), nullptr, nullptr, nullptr, nullptr);
        island.pulse.Start(false);
        Settle();
    }
    // Open, with everything where it belongs.
    void Settle()
    {
        island.progress = 1;
        island.hovering = true;
        island.pointed = -1;
        for (int i = 0; i < 200; i++) island.SlideTabs(0.03f);
    }
    POINT Middle(int tab) const
    {
        Rect r = island.TabButton(tab);
        return { r.X + r.Width / 2, r.Y + r.Height / 2 };
    }
    void Send(UINT message, POINT at, bool down) { island.Handle(message, down ? MK_LBUTTON : 0, MAKELPARAM(at.x, at.y)); }
    void Press(int tab) { Send(WM_LBUTTONDOWN, Middle(tab), true); }
    void MoveTo(POINT from, int x) // in small steps, like a hand
    {
        int step = x > from.x ? 3 : -3;
        for (POINT at = from; abs(at.x - x) > 3; at.x += step) { Send(WM_MOUSEMOVE, at, true); island.SlideTabs(0.015f); }
        Send(WM_MOUSEMOVE, { x, from.y }, true);
    }
    void Release(int x, int y = 80) { Send(WM_LBUTTONUP, { x, y }, false); }

    bool Is(std::vector<int> order) const { return Tabs::Order() == order; }

    // News arriving together is shown one after another, none lost.
    void Queue()
    {
        ShowWindow(island.window, SW_SHOWNOACTIVATE);
        island.hovering = false;
        island.progress = 0;
        for (const wchar_t* title : { L"one", L"two", L"three" }) island.Announce({ L"app", title, L"" });
        CHECK(island.notice.title == L"one" && island.queued.size() == 2);
        island.PutBack();                                // cut short, by a volume key say
        island.ShowNext();
        CHECK(island.notice.title == L"one");
        for (const wchar_t* title : { L"two", L"three" })
        {
            island.noticeUntil = 0;
            island.ShowNext();
            CHECK(island.notice.title == title);
        }
        island.noticeUntil = 0;
        island.editing = true;                           // typing is not interrupted
        island.Announce({ L"app", L"four", L"" });
        CHECK(island.queued.size() == 1 && island.notice.title == L"three");
        island.editing = false;
        island.ShowNext();
        CHECK(island.notice.title == L"four" && island.queued.empty());
        ShowWindow(island.window, SW_HIDE);              // behind something full screen
        island.noticeUntil = 0;
        for (int i = 0; i < 40; i++) island.Announce({ L"app", std::to_wstring(i), L"" });
        CHECK(island.queued.size() == Island::Held && island.queued.front().title == L"10");
        island.queued.clear();
        island.hasNotice = false;
    }

    void Clicks()
    {
        island.Select(Tab::Claude);
        Settle();
        Press((int)Tab::Music);
        CHECK(island.tab == Tab::Claude);               // not before the button is up
        POINT at = Middle((int)Tab::Music);
        Send(WM_MOUSEMOVE, { at.x + 2, at.y }, true);    // a hand is never quite still
        CHECK(!island.dragging);
        Release(at.x + 2);
        CHECK(island.tab == Tab::Music && Is({ 0, 1, 2, 3, 4 }) && island.held == -1);
        Settle();
        Send(WM_LBUTTONDOWN, Middle(Island::Gear), true);
        CHECK(island.tab == Tab::Settings);
        Release(0);
    }

    void Drags()
    {
        island.Select(Tab::Tabs);
        Settle();
        // Claude to the far right, well past the gear: it stops at the last place.
        POINT from = Middle((int)Tab::Claude);
        Press((int)Tab::Claude);
        MoveTo(from, 1200);
        CHECK(island.dragging);
        Rect dragged = island.TabButton((int)Tab::Claude), gear = island.TabButton(Island::Gear);
        CHECK(dragged.GetRight() <= gear.X);
        CHECK(Is({ 0, 2, 3, 4, 1 }));
        Release(1200, 900);                             // let go somewhere else on the screen
        CHECK(!island.dragging && island.tab == Tab::Tabs); // no click, the page stays
        Settle();
        for (int i = 1; i < Tabs::Count; i++)
            CHECK(island.TabButton(Tabs::Order()[i]).X >= island.TabButton(Tabs::Order()[i - 1]).GetRight());

        // One place to the left, then back without letting go.
        from = Middle((int)Tab::Football);
        int before = Middle((int)Tab::Music).x;
        Press((int)Tab::Football);
        MoveTo(from, before);
        CHECK(Is({ 0, 2, 4, 3, 1 }));
        MoveTo({ before, from.y }, from.x + 4);
        CHECK(Is({ 0, 2, 3, 4, 1 }));
        MoveTo({ from.x + 4, from.y }, -500);
        CHECK(Is({ 4, 0, 2, 3, 1 }));
        Release(-500);

        Tabs::Load();                                   // as after a restart
        CHECK(Is({ 4, 0, 2, 3, 1 }));
    }

    void HiddenOnes()
    {
        Tabs::SetSites(false);                          // between Football and Shelf
        Settle();
        POINT from = Middle((int)Tab::Football);
        int to = Middle((int)Tab::Shelf).x + 20;
        Press((int)Tab::Football);
        MoveTo(from, to);
        Release(to);
        std::vector<int> order = Tabs::Order(), shown;
        for (int i : order) if (island.Shown(i)) shown.push_back(i);
        CHECK((shown == std::vector<int>{ 2, 4, 3, 1 }));
        CHECK(order.size() == 5);
        Tabs::SetSites(true);
    }

    void Interrupted()
    {
        Settle();
        POINT from = Middle((int)Tab::Music);
        Press((int)Tab::Music);
        MoveTo(from, from.x + 30);
        CHECK(island.dragging);
        Send(WM_CAPTURECHANGED, { 0, 0 }, false);       // another window took the mouse
        CHECK(!island.dragging && island.held == -1);
        Press((int)Tab::Music);
        Send(WM_MOUSEMOVE, { from.x + 90, from.y }, false); // the button came up unseen
        CHECK(!island.dragging && island.held == -1);
    }
};

int main()
{
    if (FAILED(OleInitialize(nullptr))) return 2;
    GdiplusStartupInput startup;
    ULONG_PTR gdiplus = 0;
    GdiplusStartup(&gdiplus, &startup, nullptr);
    Test::Begin();
    WriteLines(DataFolder() + L"\\tabs.txt", { L"football\t1", L"sites\t1" });
    Tabs::Load();
    static IslandTest test;
    Test::Run("clicking a tab", [] { test.Clicks(); });
    Test::Run("dragging a tab", [] { test.Drags(); });
    Test::Run("past a hidden tab", [] { test.HiddenOnes(); });
    Test::Run("a drag that is interrupted", [] { test.Interrupted(); });
    Test::Run("news arriving together", [] { test.Queue(); });
    Test::End();
    int result = Test::Result("drag");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), result);
}
