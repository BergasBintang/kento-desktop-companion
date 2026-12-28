// The tabs that can be left out: Football and Sites. Off means not shown, no work and no requests.
#pragma once

namespace Tabs {
    void Load();                        // once, before the island is made
    bool Football();
    bool Sites();
    void SetFootball(bool on);
    void SetSites(bool on);
}
