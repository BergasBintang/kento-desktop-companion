// The site checks and the drop shelf.
#include "watch.h"
#include "system.h"
#include <winhttp.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

struct SitePulse::State
{
    std::mutex lock;
    std::condition_variable wake;
    bool reloaded = false, on = false;
    std::vector<Site> sites;
    std::deque<News> news;
    unsigned long long loaded = 0;      // write time of the list that was read
};

namespace {
    // Any answer below 500 means the site is there.
    bool Reachable(const std::wstring& url)
    {
        wchar_t host[256] = L"", path[1024] = L"";
        URL_COMPONENTS parts = { sizeof parts };
        parts.lpszHostName = host;
        parts.dwHostNameLength = 256;
        parts.lpszUrlPath = path;
        parts.dwUrlPathLength = 1024;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) return false;

        bool ok = false;
        HINTERNET session = WinHttpOpen(L"Kento", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        HINTERNET connection = session ? WinHttpConnect(session, host, parts.nPort, 0) : nullptr;
        HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path, nullptr, nullptr, nullptr,
            parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
        if (request)
        {
            WinHttpSetTimeouts(request, 10000, 10000, 10000, 10000);
            DWORD status = 0, size = sizeof status;
            ok = WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0)
                && WinHttpReceiveResponse(request, nullptr)
                && WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                       nullptr, &status, &size, nullptr)
                && status < 500;
        }
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
        return ok;
    }
}

std::wstring SitePulse::ListFile() { return DataFolder() + L"\\sites.txt"; }

void SitePulse::Start(bool on)
{
    state = std::make_shared<State>();
    state->on = on;
    ReloadIfSaved();
    state->reloaded = false;

    std::shared_ptr<State> s = state;
    std::thread([s] {
        auto pause = std::chrono::seconds(3);
        for (;;)
        {
            std::vector<Site> sites;
            {
                std::unique_lock<std::mutex> hold(s->lock);
                s->wake.wait_for(hold, pause, [&] { return s->reloaded; });
                s->wake.wait(hold, [&] { return s->on; });
                s->reloaded = false;
                sites = s->sites;
            }
            pause = std::chrono::seconds(60);
            for (const Site& site : sites)
            {
                if (!NetworkAvailable()) break; // our problem, not the site's
                {
                    std::lock_guard<std::mutex> hold(s->lock);
                    if (!s->on) break;
                }
                bool ok = Reachable(site.url);
                std::lock_guard<std::mutex> hold(s->lock);
                if (!s->on) break;
                for (Site& current : s->sites)
                {
                    if (current.url != site.url) continue;
                    current.failures = ok ? 0 : current.failures + 1;
                    if (!ok && current.failures < 2) continue;
                    if (current.up == (ok ? 1 : 0)) continue;
                    if (!ok || current.up == 0)
                        s->news.push_back({ ok ? L"up" : L"down", current.name, ok ? L"Back online." : L"Not responding." });
                    current.up = ok ? 1 : 0;
                }
            }
        }
    }).detach();
}

void SitePulse::SetOn(bool on)
{
    {
        std::lock_guard<std::mutex> hold(state->lock);
        state->on = on;
        state->news.clear();
        for (Site& site : state->sites) { site.up = -1; site.failures = 0; }
        state->reloaded = on;           // look at once
    }
    state->wake.notify_all();
}

std::vector<Site> SitePulse::Sites() const
{
    std::lock_guard<std::mutex> hold(state->lock);
    return state->sites;
}

bool SitePulse::AnyDown() const
{
    std::lock_guard<std::mutex> hold(state->lock);
    for (const Site& site : state->sites)
        if (site.up == 0) return true;
    return false;
}

// Picks up edits to the list as soon as it is saved.
bool SitePulse::ReloadIfSaved()
{
    unsigned long long written = LastWrite(ListFile());
    if (written == state->loaded) return false;
    std::vector<std::wstring> lines;
    if (!ReadLines(ListFile(), lines)) return false; // still being saved: try again shortly

    {
        std::lock_guard<std::mutex> hold(state->lock);
        std::vector<Site> list;
        for (const std::wstring& line : lines)
        {
            size_t space = line.find(L' ');
            if (space == std::wstring::npos || space == 0 || line[0] == L'#' || list.size() >= 4) continue;
            Site site;
            site.name = line.substr(0, space);
            site.url = Trim(line.substr(space));
            if (site.url.empty()) continue;
            for (const Site& known : state->sites)
                if (known.url == site.url) { site.up = known.up; site.failures = known.failures; }
            list.push_back(site);
        }
        state->sites = list;
        state->loaded = written;
        state->reloaded = true;
    }
    state->wake.notify_all();
    return true;
}

bool SitePulse::TakeNews(News& news)
{
    std::lock_guard<std::mutex> hold(state->lock);
    if (state->news.empty()) return false;
    news = state->news.front();
    state->news.pop_front();
    return true;
}

namespace {
    std::wstring ShelfRecord() { return DataFolder() + L"\\shelf.txt"; }
}

Shelf::Shelf()
{
    ReadLines(ShelfRecord(), items);
    Prune();
}

void Shelf::Add(const std::vector<std::wstring>& paths)
{
    for (const std::wstring& path : paths)
    {
        items.erase(std::remove(items.begin(), items.end(), path), items.end());
        items.insert(items.begin(), path);
    }
    if (items.size() > Capacity) items.resize(Capacity);
    Save();
}

void Shelf::Remove(size_t index)
{
    items.erase(items.begin() + index);
    Save();
}

void Shelf::Prune()
{
    items.erase(std::remove_if(items.begin(), items.end(), [](const std::wstring& p) { return !Exists(p); }),
                items.end());
}

void Shelf::Save() const
{
    EnsureDataFolder();
    WriteLines(ShelfRecord(), items);
}
