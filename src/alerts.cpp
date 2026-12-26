// Windows gives unpackaged programs no notification events, and its official list leaves out which
// website a browser notification came from. So this reads the store behind it, read-only. The layout
// is not documented: if a Windows update changes it, the island just stays quiet.
#include "alerts.h"
#include <winsqlite/winsqlite3.h>
#include <shlobj.h>
#include <shlwapi.h>

namespace {
    const wchar_t* const BannerKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings\\";
    const wchar_t* const WhatsApp = L"web.whatsapp.com";
    const int Offered[Alerts::Durations] = { 3, 5, 8 };

    std::wstring ListFile() { return DataFolder() + L"\\alerts.txt"; }

    std::wstring Unescape(std::wstring text)
    {
        static const wchar_t* const Codes[][2] = {
            { L"&#10;", L" " }, { L"&#13;", L" " }, { L"&lt;", L"<" }, { L"&gt;", L">" },
            { L"&quot;", L"\"" }, { L"&apos;", L"'" }, { L"&amp;", L"&" } };
        for (auto& code : Codes)
            for (size_t at = 0; (at = text.find(code[0], at)) != std::wstring::npos; at++)
                text.replace(at, wcslen(code[0]), code[1]);
        for (wchar_t& c : text)
            if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
        return text;
    }

    // The <text> lines of a toast in order, with the "attribution" line (the website) kept apart.
    void Parse(const std::wstring& xml, std::vector<std::wstring>& lines, std::wstring& attribution)
    {
        for (size_t open = xml.find(L"<text"); open != std::wstring::npos; open = xml.find(L"<text", open + 5))
        {
            size_t start = xml.find(L'>', open);
            if (start == std::wstring::npos || xml[start - 1] == L'/') continue;
            size_t end = xml.find(L"</text>", start);
            if (end == std::wstring::npos) break;
            std::wstring value = Unescape(Trim(xml.substr(start + 1, end - start - 1)));
            if (xml.substr(open, start - open).find(L"attribution") != std::wstring::npos) attribution = value;
            else if (!value.empty()) lines.push_back(value);
        }
    }

    bool IsBrowser(const std::wstring& app)
    {
        for (const wchar_t* name : { L"Chrome", L"MSEdge", L"Microsoft.MicrosoftEdge", L"Brave", L"Firefox" })
            if (app.compare(0, wcslen(name), name) == 0) return true;
        return false;
    }

    // A name Windows keeps in the registry, which may point into a program's resources.
    std::wstring Registered(HKEY root, const std::wstring& app)
    {
        wchar_t value[512] = L"", loaded[256] = L"";
        DWORD size = sizeof value;
        if (RegGetValueW(root, (L"Software\\Classes\\AppUserModelId\\" + app).c_str(), L"DisplayName",
                         RRF_RT_REG_SZ, nullptr, value, &size) != ERROR_SUCCESS) return L"";
        if (value[0] != L'@') return value;
        return SUCCEEDED(SHLoadIndirectString(value, loaded, 256, nullptr)) ? loaded : L"";
    }

    // The name Windows shows for an app, or empty.
    std::wstring AppName(const std::wstring& app)
    {
        std::wstring result;
        IShellItem* item = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + app).c_str(), nullptr, IID_PPV_ARGS(&item))))
        {
            PWSTR text = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &text))) { result = text; CoTaskMemFree(text); }
            item->Release();
        }
        if (result.empty()) result = Registered(HKEY_CURRENT_USER, app);
        if (result.empty()) result = Registered(HKEY_LOCAL_MACHINE, app);
        return result;
    }

    bool ByName(const AlertSource& a, const AlertSource& b) { return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0; }

    std::wstring Column(sqlite3_stmt* row, int i)
    {
        const char* bytes = (const char*)sqlite3_column_blob(row, i);
        return bytes ? Widen(std::string(bytes, sqlite3_column_bytes(row, i))) : L"";
    }
}

Alerts::Alerts()
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    seen = ((long long)now.dwHighDateTime << 32) | now.dwLowDateTime;
    Load();
}

void Alerts::Load()
{
    std::vector<std::wstring> lines;
    if (!ReadLines(ListFile(), lines))
    {
        sources.push_back({ L"Chrome", WhatsApp, L"WhatsApp", true, false });
        return;
    }
    bool everyMessage = false; // the single setting older versions had
    for (const std::wstring& line : lines)
    {
        std::vector<std::wstring> part;
        for (size_t start = 0;;)
        {
            size_t end = line.find(L'\t', start);
            part.push_back(line.substr(start, end - start));
            if (end == std::wstring::npos) break;
            start = end + 1;
        }
        if (part[0] == L"preview" && part.size() == 2) everyMessage = part[1] == L"1";
        else if (part[0] == L"seconds" && part.size() == 2)
        {
            for (int value : Offered)
                if (std::to_wstring(value) == part[1]) seconds = value;
        }
        else if (part[0] == L"source" && (part.size() == 5 || part.size() == 6))
            sources.push_back({ part[1], part[2], part[3], part[4] == L"1", part.size() == 6 ? part[5] == L"1" : everyMessage });
    }
}

void Alerts::Save() const
{
    std::vector<std::wstring> lines = { L"seconds\t" + std::to_wstring(seconds) };
    for (const AlertSource& s : sources)
        lines.push_back(L"source\t" + s.app + L"\t" + s.site + L"\t" + s.name + L"\t" + (s.island ? L"1" : L"0") +
                        L"\t" + (s.message ? L"1" : L"0"));
    EnsureDataFolder();
    WriteLines(ListFile(), lines);
}

// The source's place in the list, adding it if it is new.
size_t Alerts::Find(const std::wstring& app, const std::wstring& site)
{
    for (size_t i = 0; i < sources.size(); i++)
        if (sources[i].app == app && sources[i].site == site) return i;
    std::wstring name = site == WhatsApp ? L"WhatsApp" : !site.empty() ? site : AppName(app);
    if (name.empty()) name = app.substr(app.find_last_of(L".!\\") + 1);
    // WhatsApp stays on in any browser.
    AlertSource added = { app, site, name, site == WhatsApp, false };
    auto place = sources.insert(std::upper_bound(sources.begin(), sources.end(), added, ByName), added);
    size_t index = place - sources.begin();
    Save();
    return index;
}

bool Alerts::TakeNews(Alert& news)
{
    if (!store)
    {
        wchar_t local[MAX_PATH] = L"";
        GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        std::string path = Narrow(std::wstring(local) + L"\\Microsoft\\Windows\\Notifications\\wpndatabase.db");
        if (sqlite3_open_v2(path.c_str(), &store, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK)
        {
            sqlite3_close(store);
            store = nullptr;
            return false;
        }
    }
    // The first pass takes in everything already stored, to fill the list; later ones only what is new.
    const char* query =
        "SELECT n.ArrivalTime, h.PrimaryId, n.Payload FROM Notification n JOIN NotificationHandler h "
        "ON h.RecordId = n.HandlerId WHERE n.Type = 'toast' AND n.ArrivalTime > ?1 ORDER BY n.ArrivalTime";
    sqlite3_stmt* row = nullptr;
    if (sqlite3_prepare_v2(store, query, -1, &row, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_int64(row, 1, scanned);
    bool found = false;
    while (sqlite3_step(row) == SQLITE_ROW)
    {
        long long arrived = sqlite3_column_int64(row, 0);
        scanned = arrived;
        std::wstring app = Column(row, 1), site;
        std::vector<std::wstring> lines;
        Parse(Column(row, 2), lines, site);
        if (app.empty()) continue;
        if (!IsBrowser(app)) site.clear();
        const AlertSource& source = sources[Find(app, site)];
        if (arrived <= seen || !source.island || lines.empty()) continue;
        news = { source.name, lines[0], lines.size() > 1 ? lines[1] : L"", source.message };
        found = true;
    }
    sqlite3_finalize(row);
    return found;
}

void Alerts::SetIsland(size_t index, bool on)
{
    if (index >= sources.size()) return;
    sources[index].island = on;
    Save();
}

bool Alerts::Popup(size_t index) const
{
    DWORD value = 1, size = sizeof value;
    if (index < sources.size())
        RegGetValueW(HKEY_CURRENT_USER, (BannerKey + sources[index].app).c_str(), L"ShowBanner", RRF_RT_REG_DWORD,
                     nullptr, &value, &size);
    return value != 0;
}

// The same value the "Show notification banners" box in Windows Settings writes.
void Alerts::SetPopup(size_t index, bool on)
{
    if (index >= sources.size()) return;
    DWORD value = on ? 1 : 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, (BannerKey + sources[index].app).c_str(), L"ShowBanner", REG_DWORD,
                    &value, sizeof value);
}

void Alerts::SetMessage(size_t index, bool on)
{
    if (index >= sources.size()) return;
    sources[index].message = on;
    Save();
}

// Windows keeps a settings key for every app that can notify; those that have done so carry a time.
// Websites are only known once they send something, so browsers are left to TakeNews.
void Alerts::Refresh()
{
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, BannerKey, 0, KEY_READ, &key) == ERROR_SUCCESS)
    {
        wchar_t id[256];
        for (DWORD i = 0, length = 256; RegEnumKeyExW(key, i, id, &length, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS; i++, length = 256)
        {
            std::wstring app = id;
            bool known = IsBrowser(app) || std::find(unnamed.begin(), unnamed.end(), app) != unnamed.end();
            for (const AlertSource& s : sources) known |= s.app == app;
            if (known || RegGetValueW(key, id, L"LastNotificationAddedTime", RRF_RT_ANY, nullptr, nullptr, nullptr) != ERROR_SUCCESS) continue;
            std::wstring name = AppName(app);
            if (name.empty()) unnamed.push_back(app);
            else sources.push_back({ app, L"", name, false, false });
        }
        RegCloseKey(key);
    }
    std::sort(sources.begin(), sources.end(), ByName);
    Save();
}

void Alerts::NextSeconds()
{
    for (int i = 0; i < Durations; i++)
        if (Offered[i] == seconds) { seconds = Offered[(i + 1) % Durations]; break; }
    Save();
}
