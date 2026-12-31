// Notifications from other apps: which ones may show on the island, and which keep the Windows popup.
#pragma once
#include "common.h"

struct sqlite3;

// An app, or one website in a browser.
struct AlertSource
{
    std::wstring app, site, name;       // app is the Windows id; site is empty unless it is a browser
    bool island = false;                // new ones stay off, so private alerts are not shown unasked
    bool message = false;               // show the text too, not only the title
};

struct Alert
{
    std::wstring name, title, body;
    bool message;
};

class Alerts
{
public:
    static const int Durations = 3;

    Alerts();                                       // only what arrives from now on is announced
    std::vector<Alert> TakeNews();                  // every allowed one since the last call, oldest first
    const std::vector<AlertSource>& Sources() const { return sources; }

    void SetIsland(size_t index, bool on);
    bool Popup(size_t index) const;                 // Windows' own banner for the app
    void SetPopup(size_t index, bool on);

    void SetMessage(size_t index, bool on);
    void Refresh();                                 // adds apps Windows has notified for, and sorts
    int Seconds() const { return seconds; }
    void NextSeconds();

private:
    std::vector<AlertSource> sources;
    std::vector<std::wstring> unnamed;  // apps Windows no longer has a name for
    int seconds = 5;
    sqlite3* store = nullptr;
    long long seen = 0, scanned = 0;    // arrival times, as FILETIMEs

    void Load();
    void Save() const;
    size_t Find(const std::wstring& app, const std::wstring& site);
};
