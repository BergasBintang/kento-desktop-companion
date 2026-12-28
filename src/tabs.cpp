#include "tabs.h"
#include "watch.h"

namespace {
    bool football = false, sites = false;

    std::wstring File() { return DataFolder() + L"\\tabs.txt"; }

    void Save()
    {
        EnsureDataFolder();
        WriteLines(File(), { std::wstring(L"football\t") + (football ? L"1" : L"0"), std::wstring(L"sites\t") + (sites ? L"1" : L"0") });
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
    std::vector<std::wstring> lines;
    if (!ReadLines(File(), lines)) { Save(); return; }
    for (const std::wstring& line : lines)
    {
        if (line.compare(0, 9, L"football\t") == 0) football = line.substr(9) == L"1";
        if (line.compare(0, 6, L"sites\t") == 0) sites = line.substr(6) == L"1";
    }
}

bool Tabs::Football() { return football; }
bool Tabs::Sites() { return sites; }
void Tabs::SetFootball(bool on) { football = on; Save(); }
void Tabs::SetSites(bool on) { sites = on; Save(); }
