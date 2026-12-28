#include "tabs.h"
#include "watch.h"

namespace {
    bool football = false, sites = false;
    const wchar_t* const Names[Tabs::Count] = { L"sites", L"claude", L"shelf", L"music", L"football" };
    std::vector<int> order = { 0, 1, 2, 3, 4 };

    std::wstring File() { return DataFolder() + L"\\tabs.txt"; }

    void Save()
    {
        EnsureDataFolder();
        std::wstring names;
        for (int tab : order) names += (names.empty() ? L"" : L" ") + std::wstring(Names[tab]);
        WriteLines(File(), { std::wstring(L"football\t") + (football ? L"1" : L"0"), std::wstring(L"sites\t") + (sites ? L"1" : L"0"),
                             L"order\t" + names });
    }

    // Whatever the file says, every tab is in it once: unknown names are dropped, missing ones follow at the end.
    std::vector<int> ReadOrder(const std::wstring& names)
    {
        std::vector<int> result;
        for (size_t start = 0; start < names.size();)
        {
            size_t end = std::min(names.find(L' ', start), names.size());
            for (int tab = 0; tab < Tabs::Count; tab++)
                if (names.substr(start, end - start) == Names[tab] && std::find(result.begin(), result.end(), tab) == result.end())
                    result.push_back(tab);
            start = end + 1;
        }
        for (int tab = 0; tab < Tabs::Count; tab++)
            if (std::find(result.begin(), result.end(), tab) == result.end()) result.push_back(tab);
        return result;
    }

    // Before 0.3.0 both were always there: they stay for whoever used them.
    bool HasClub()
    {
        std::vector<std::wstring> lines;
        return ReadLines(DataFolder() + L"\\football.txt", lines) && lines.size() >= 2 && !lines[1].empty();
    }

    bool HasSites()
    {
        std::vector<std::wstring> lines;
        ReadLines(SitePulse::ListFile(), lines);
        for (const std::wstring& line : lines)
        {
            size_t space = line.find(L' ');
            if (space == std::wstring::npos || space == 0 || line[0] == L'#') continue;
            std::wstring address = Trim(line.substr(space));
            // Older versions listed this one themselves.
            if (!address.empty() && address != L"https://example.com") return true;
        }
        return false;
    }
}

void Tabs::Load()
{
    football = HasClub();
    sites = HasSites();
    order = ReadOrder(L"");
    std::vector<std::wstring> lines;
    if (!ReadLines(File(), lines)) { Save(); return; }
    for (const std::wstring& line : lines)
    {
        if (line.compare(0, 9, L"football\t") == 0) football = line.substr(9) == L"1";
        if (line.compare(0, 6, L"sites\t") == 0) sites = line.substr(6) == L"1";
        if (line.compare(0, 6, L"order\t") == 0) order = ReadOrder(line.substr(6));
    }
}

const std::vector<int>& Tabs::Order() { return order; }

void Tabs::Move(int tab, int by)
{
    int at = (int)(std::find(order.begin(), order.end(), tab) - order.begin()), to = at + by;
    if (at >= Count || to < 0 || to >= Count) return;
    std::swap(order[at], order[to]);
    Save();
}

bool Tabs::Football() { return football; }
bool Tabs::Sites() { return sites; }
void Tabs::SetFootball(bool on) { football = on; Save(); }
void Tabs::SetSites(bool on) { sites = on; Save(); }
