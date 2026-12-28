// What the island keeps an eye on: Claude Code sessions, your websites and the drop shelf.
#pragma once
#include "common.h"
#include <memory>

struct ClaudeSession
{
    std::wstring id, project, state;    // state: "waiting", "working", "finished", "idle" or "running"
    ULONGLONG since;                    // when that began, in milliseconds since 1970
    DWORD process = 0;                  // 0 when only a hook told of it
};

// Something worth announcing in the island.
struct News
{
    std::wstring kind, title, message;  // kind: "waiting", "finished", "up" or "down"
};

namespace ClaudeWatch {
    // Run as a Claude Code hook ("Kento.exe --claude"): leave a small note for the bar.
    void WriteFromHook();
    unsigned long long Clock();         // milliseconds since 1970
    // Brings the session list up to date and returns the announcements to show. Every Claude Code
    // process on this PC is in it, whichever program started it.
    std::vector<News> Read(std::vector<ClaudeSession>& sessions);
}

struct Site
{
    std::wstring name, url;
    int up = -1;                        // -1 until first checked, then 0 or 1
    int failures = 0;
};

// Visits each public page once a minute, on its own thread. Two misses in a row count as down.
class SitePulse
{
public:
    static std::wstring ListFile();
    void Start(bool on);
    void SetOn(bool on);                // off: no visits and no news
    std::vector<Site> Sites() const;
    bool AnyDown() const;
    bool ReloadIfSaved();               // true when the list changed
    bool TakeNews(News& news);

private:
    struct State;
    std::shared_ptr<State> state;       // shared with the checking thread
};

// Files parked on the island. Only their paths are remembered; the files are never moved.
class Shelf
{
public:
    static const size_t Capacity = 4;
    std::vector<std::wstring> items;

    Shelf();
    void Add(const std::vector<std::wstring>& paths);
    void Remove(size_t index);
    void Prune();

private:
    void Save() const;
};
