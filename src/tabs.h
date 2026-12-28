// The order of the tabs, and the two that can be left out: Football and Sites. Off means not shown, no work
// and no requests.
#pragma once
#include <vector>

namespace Tabs {
    void Load();                        // once, before the island is made
    bool Football();
    bool Sites();
    void SetFootball(bool on);
    void SetSites(bool on);

    const int Count = 5;                // sites, claude, shelf, music, football: numbered as in Island::Tab
    const std::vector<int>& Order();    // every one of them once, from left to right; dragged in the row
    void Move(int tab, int by);         // -1 is one place to the left, 1 to the right
}
