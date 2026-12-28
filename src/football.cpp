// Fetches the club's figures on a thread of its own: often while a match is on, rarely otherwise.
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include "football.h"
#include <winhttp.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

using namespace winrt::Windows::Data::Json;

const Football::League Football::Leagues[Football::LeagueCount] = {
    { L"eng.1", L"Premier League" }, { L"esp.1", L"LaLiga" }, { L"ita.1", L"Serie A" }, { L"ger.1", L"Bundesliga" },
    { L"fra.1", L"Ligue 1" }, { L"ned.1", L"Eredivisie" }, { L"por.1", L"Primeira Liga" }, { L"idn.1", L"Super League" },
};

namespace {
    using Football::Competition;
    using Football::Match;
    using Football::Team;

    const unsigned long long Minute = 600000000ull; // in FILETIME units

    struct Cup { const wchar_t* leagues; const wchar_t* slug; const wchar_t* name; };
    // Every competition a club of these leagues could be in. The feed says which ones it is in.
    const Cup Cups[] = {
        { L"eng.1", L"eng.fa", L"FA Cup" }, { L"eng.1", L"eng.league_cup", L"Carabao" }, { L"eng.1", L"eng.charity", L"Shield" },
        { L"esp.1", L"esp.copa_del_rey", L"Copa" }, { L"esp.1", L"esp.super_cup", L"Supercopa" },
        { L"ita.1", L"ita.coppa_italia", L"Coppa" }, { L"ita.1", L"ita.super_cup", L"Supercoppa" },
        { L"ger.1", L"ger.dfb_pokal", L"Pokal" }, { L"ger.1", L"ger.super_cup", L"Supercup" },
        { L"fra.1", L"fra.coupe_de_france", L"Coupe" }, { L"fra.1", L"fra.super_cup", L"Troph\u00E9e" },
        { L"ned.1", L"ned.cup", L"KNVB Cup" }, { L"ned.1", L"ned.supercup", L"Shield" },
        { L"por.1", L"por.taca.portugal", L"Ta\u00E7a" },
        { L"eng esp ita ger fra ned por", L"uefa.champions", L"UCL" },
        { L"eng esp ita ger fra ned por", L"uefa.europa", L"Europa" },
        { L"eng esp ita ger fra ned por", L"uefa.europa.conf", L"Conf." },
        { L"eng esp ita ger fra ned por", L"uefa.super_cup", L"Super Cup" },
        { L"eng esp ita ger fra ned por", L"fifa.cwc", L"Club WC" },
        { L"idn.1", L"afc.champions", L"ACL" }, { L"idn.1", L"afc.cup", L"ACL Two" },
    };

    unsigned long long Clock()
    {
        FILETIME file;
        GetSystemTimeAsFileTime(&file);
        return ((unsigned long long)file.dwHighDateTime << 32) | file.dwLowDateTime;
    }

    // Never destroyed: the thread may still be using them while the program ends.
    std::mutex& lock = *new std::mutex;
    std::condition_variable& wake = *new std::condition_variable;
    Football::View& view = *new Football::View;
    std::map<int, std::vector<Team>>& teams = *new std::map<int, std::vector<Team>>;
    std::deque<News>& news = *new std::deque<News>;
    int wantedTeams = -1;
    unsigned chosen = 0;                // goes up when another club is picked
    bool poked = false;
    std::atomic<bool> on{ false };

    std::wstring ClubFile() { return DataFolder() + L"\\football.txt"; }

    void Save()
    {
        EnsureDataFolder();
        WriteLines(ClubFile(), { Football::Leagues[view.league].slug, view.club.id, view.club.name,
                                 view.alerts ? L"1" : L"0" });
    }

    std::string Get(const std::wstring& path)
    {
        std::string body;
        HINTERNET session = WinHttpOpen(L"Kento", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        HINTERNET connection = session ? WinHttpConnect(session, L"site.api.espn.com", INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
        HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr, nullptr, nullptr,
                                                            WINHTTP_FLAG_SECURE) : nullptr;
        if (request)
        {
            WinHttpSetTimeouts(request, 10000, 10000, 10000, 20000);
            DWORD status = 0, size = sizeof status;
            if (WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr) &&
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status,
                                    &size, nullptr) && status == 200)
            {
                char chunk[16384];
                DWORD got = 0;
                BOOL ok;
                while ((ok = WinHttpReadData(request, chunk, sizeof chunk, &got)) && got > 0 && body.size() < 4000000)
                    body.append(chunk, got);
                if (!ok) body.clear();
            }
        }
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
        return body;
    }

    bool Fetch(const std::wstring& path, JsonObject& into)
    {
        if (!on) return false;              // switched off meanwhile
        std::string body = Get(path);
        return !body.empty() && JsonObject::TryParse(winrt::hstring(Widen(body)), into);
    }

    // Anything the feed leaves out reads as empty.
    JsonObject Object(const JsonObject& from, const wchar_t* key)
    {
        if (from && from.HasKey(key) && from.GetNamedValue(key).ValueType() == JsonValueType::Object)
            return from.GetNamedObject(key);
        return JsonObject();
    }
    JsonArray Array(const JsonObject& from, const wchar_t* key)
    {
        if (from && from.HasKey(key) && from.GetNamedValue(key).ValueType() == JsonValueType::Array)
            return from.GetNamedArray(key);
        return JsonArray();
    }
    std::wstring String(const JsonObject& from, const wchar_t* key)
    {
        if (from && from.HasKey(key) && from.GetNamedValue(key).ValueType() == JsonValueType::String)
            return std::wstring(from.GetNamedString(key));
        return L"";
    }
    JsonObject At(const JsonArray& from, uint32_t i)
    {
        if (i < from.Size() && from.GetAt(i).ValueType() == JsonValueType::Object) return from.GetObjectAt(i);
        return JsonObject();
    }

    void Kickoff(const std::wstring& date, Match& match)
    {
        SYSTEMTIME utc = {}, local = {};
        int y, mo, d, h, mi;
        if (swscanf_s(date.c_str(), L"%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) != 5) return;
        utc.wYear = (WORD)y; utc.wMonth = (WORD)mo; utc.wDay = (WORD)d; utc.wHour = (WORD)h; utc.wMinute = (WORD)mi;
        FILETIME file;
        if (!SystemTimeToFileTime(&utc, &file) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) return;
        match.kickoff = ((unsigned long long)file.dwHighDateTime << 32) | file.dwLowDateTime;
        wchar_t day[32] = L"", time[16] = L"";
        GetDateFormatEx(L"en-GB", 0, &local, L"ddd d MMM", day, 32, nullptr);
        swprintf_s(time, L"%02d:%02d", local.wHour, local.wMinute);
        match.when = std::wstring(day) + L", " + time;
    }

    Match Read(const JsonObject& event)
    {
        Match match;
        JsonObject competition = At(Array(event, L"competitions"), 0);
        JsonObject status = Object(competition.HasKey(L"status") ? competition : event, L"status");
        match.state = String(Object(status, L"type"), L"state");
        match.clock = String(Object(status, L"type"), L"shortDetail");
        JsonArray sides = Array(competition, L"competitors");
        if (sides.Size() < 2) return match;
        for (uint32_t i = 0; i < 2; i++)
        {
            JsonObject side = At(sides, i), team = Object(side, L"team");
            // The score is a text in one list and an object in another.
            std::wstring goals = String(side, L"score");
            if (goals.empty()) goals = String(Object(side, L"score"), L"displayValue");
            std::wstring name = String(team, L"shortDisplayName");
            if (String(side, L"homeAway") == L"home")
            {
                match.home = name;
                match.homeId = String(team, L"id");
                match.homeGoals = _wtoi(goals.c_str());
            }
            else
            {
                match.away = name;
                match.awayGoals = _wtoi(goals.c_str());
            }
        }
        Kickoff(String(event, L"date"), match);
        match.id = String(event, L"id");
        return match;
    }

    bool Plays(const JsonObject& event, const std::wstring& club)
    {
        JsonArray sides = Array(At(Array(event, L"competitions"), 0), L"competitors");
        for (uint32_t i = 0; i < sides.Size(); i++)
            if (String(Object(At(sides, i), L"team"), L"id") == club) return true;
        return false;
    }

    std::wstring Site(const std::wstring& slug) { return L"/apis/site/v2/sports/soccer/" + slug; }

    void Table(Competition& competition)
    {
        JsonObject json;
        if (!Fetch(L"/apis/v2/sports/soccer/" + competition.slug + L"/standings", json)) return;
        JsonArray entries = Array(Object(At(Array(json, L"children"), 0), L"standings"), L"entries");
        std::vector<Football::Row> table;
        for (uint32_t i = 0; i < entries.Size(); i++)
        {
            JsonObject entry = At(entries, i), team = Object(entry, L"team");
            Football::Row row;
            row.id = String(team, L"id");
            row.name = String(team, L"shortDisplayName");
            JsonArray stats = Array(entry, L"stats");
            for (uint32_t s = 0; s < stats.Size(); s++)
            {
                JsonObject stat = At(stats, s);
                if (!stat.HasKey(L"value") || stat.GetNamedValue(L"value").ValueType() != JsonValueType::Number) continue;
                std::wstring name = String(stat, L"name");
                int value = (int)stat.GetNamedNumber(L"value");
                if (name == L"rank") row.rank = value;
                else if (name == L"gamesPlayed") row.played = value;
                else if (name == L"pointDifferential") row.difference = value;
                else if (name == L"points") row.points = value;
            }
            table.push_back(row);
        }
        std::sort(table.begin(), table.end(), [](const Football::Row& a, const Football::Row& b) { return a.rank < b.rank; });
        competition.table = table;
    }

    // Which match is being played or comes next, and which was played last.
    void Pick(Competition& competition)
    {
        competition.current = competition.last = Match();
        unsigned long long now = Clock();
        for (const Match& match : competition.matches)
        {
            if (match.state == L"post") competition.last = match;
            else if (competition.current.id.empty() &&
                     (match.state == L"in" || match.kickoff + 180 * Minute > now)) competition.current = match;
        }
    }

    // The season's matches in one competition: those played and those to come. False when unreachable.
    bool Season(Competition& competition, const std::wstring& club)
    {
        std::vector<Match> matches;
        const std::wstring path = Site(competition.slug) + L"/teams/" + club + L"/schedule";
        for (const std::wstring& query : { std::wstring(), std::wstring(L"?fixture=true") })
        {
            JsonObject json;
            if (!Fetch(path + query, json)) return false;
            JsonArray events = Array(json, L"events");
            for (uint32_t i = 0; i < events.Size(); i++)
            {
                Match match = Read(At(events, i));
                bool known = false;
                for (const Match& other : matches) known |= other.id == match.id;
                if (!match.id.empty() && !known) matches.push_back(match);
            }
        }
        std::sort(matches.begin(), matches.end(), [](const Match& a, const Match& b) { return a.kickoff < b.kickoff; });
        competition.matches = matches;
        Pick(competition);
        return true;
    }

    // Asks every competition the club's country could put it in. False if any could not be asked.
    bool Discover(Football::View& now)
    {
        std::wstring league = Football::Leagues[now.league].slug, country = league.substr(0, 3);
        std::vector<std::pair<std::wstring, std::wstring>> asked = { { league, L"League" } };
        for (const Cup& cup : Cups)
            if (std::wstring(cup.leagues) == league || std::wstring(cup.leagues).find(L' ') != std::wstring::npos &&
                std::wstring(cup.leagues).find(country) != std::wstring::npos)
                asked.push_back({ cup.slug, cup.name });

        std::vector<Competition> found;
        bool all = true;
        for (const auto& one : asked)
        {
            Competition competition;
            competition.slug = one.first;
            competition.name = one.second;
            for (const Competition& old : now.competitions)
                if (old.slug == competition.slug) competition = old;
            if (!Season(competition, now.club.id)) all = false;
            if (competition.matches.empty()) continue;
            found.push_back(competition);
        }
        now.competitions = found;
        return all;
    }

    bool Near(const Match& match)
    {
        if (match.state == L"in") return true;
        unsigned long long time = Clock();
        return match.state == L"pre" && match.kickoff < time + 5 * Minute && match.kickoff + 180 * Minute > time;
    }

    // One match's report: its score as it stands, and who scored.
    bool Report(Competition& competition, Match& match)
    {
        JsonObject json;
        if (!Fetch(Site(competition.slug) + L"/summary?event=" + match.id, json)) return false;
        JsonObject game = At(Array(Object(json, L"header"), L"competitions"), 0);
        JsonObject type = Object(Object(game, L"status"), L"type");
        JsonArray sides = Array(game, L"competitors");
        if (String(type, L"state").empty() || sides.Size() < 2) return false;
        match.state = String(type, L"state");
        match.clock = String(type, L"shortDetail");
        for (uint32_t i = 0; i < 2; i++)
        {
            JsonObject side = At(sides, i);
            (String(side, L"homeAway") == L"home" ? match.homeGoals : match.awayGoals) = _wtoi(String(side, L"score").c_str());
        }
        competition.goals.clear();
        competition.goalsOf = match.id;
        JsonArray details = Array(game, L"details");
        for (uint32_t i = 0; i < details.Size(); i++)
        {
            JsonObject detail = At(details, i);
            if (!detail.HasKey(L"scoringPlay") || detail.GetNamedValue(L"scoringPlay").ValueType() != JsonValueType::Boolean ||
                !detail.GetNamedBoolean(L"scoringPlay")) continue;
            JsonObject who = Object(At(Array(detail, L"participants"), 0), L"athlete");
            std::wstring name = String(who, L"shortName");
            if (name.empty()) name = String(who, L"displayName");
            competition.goals.push_back({ String(Object(detail, L"team"), L"id"), name,
                                          String(Object(detail, L"clock"), L"displayValue") });
        }
        return true;
    }

    // Follows the matches that are on, and fills in the scorers of the ones on show.
    bool Follow(Football::View& now)
    {
        bool ok = true;
        for (Competition& competition : now.competitions)
        {
            if (Near(competition.current))
            {
                Match match = competition.current;
                if (Report(competition, match))
                {
                    competition.current = match;
                    for (Match& kept : competition.matches)
                        if (kept.id == match.id) kept = match;
                }
                else ok = false;
            }
            else
            {
                Match shown = competition.current.state == L"post" ? competition.current : competition.last;
                if (!shown.id.empty() && competition.goalsOf != shown.id) Report(competition, shown);
            }
        }
        return ok;
    }

    void Goals(const Football::View& before, const Football::View& now)
    {
        if (!now.alerts) return;
        for (const Competition& competition : now.competitions)
            for (const Competition& old : before.competitions)
            {
                if (old.slug != competition.slug) continue;
                const Match& a = old.current;
                const Match& b = competition.current;
                // Also the poll in which the match ends, so that a last-minute goal is told.
                if (b.id.empty() || a.id != b.id || a.state == L"post") continue;
                bool atHome = b.homeId == now.club.id;
                int ours = atHome ? b.homeGoals - a.homeGoals : b.awayGoals - a.awayGoals;
                int theirs = atHome ? b.awayGoals - a.awayGoals : b.homeGoals - a.homeGoals;
                std::wstring score = b.home + L" " + std::to_wstring(b.homeGoals) + L" - " +
                                     std::to_wstring(b.awayGoals) + L" " + b.away;
                auto scorer = [&](bool club) {
                    std::wstring last;
                    for (const Football::Goal& goal : competition.goals)
                        if ((goal.teamId == now.club.id) == club) last = goal.who + L" " + goal.minute;
                    return last.empty() ? b.clock : last;
                };
                if (ours > 0) news.push_back({ L"goal", L"Goal! " + scorer(true), score });
                if (theirs > 0)
                    news.push_back({ L"conceded", L"Goal for " + (atHome ? b.away : b.home) + L"  \u00B7  " + scorer(false), score });
            }
    }

    void FetchTeams(int league)
    {
        JsonObject json;
        if (!Fetch(Site(Football::Leagues[league].slug) + L"/teams", json)) return;
        JsonArray list = Array(At(Array(At(Array(json, L"sports"), 0), L"leagues"), 0), L"teams");
        std::vector<Team> found;
        for (uint32_t i = 0; i < list.Size(); i++)
        {
            JsonObject team = Object(At(list, i), L"team");
            found.push_back({ String(team, L"id"), String(team, L"shortDisplayName") });
        }
        std::sort(found.begin(), found.end(), [](const Team& a, const Team& b) { return a.name < b.name; });
        std::lock_guard<std::mutex> held(lock);
        teams[league] = found;
    }

    void Run()
    {
        winrt::init_apartment();
        ULONGLONG slowAt = 0, discoverAt = 0;
        unsigned seen = ~0u;
        for (;;)
        {
            Football::View now;
            unsigned picked;
            int browse;
            {
                std::unique_lock<std::mutex> held(lock);
                wake.wait(held, [] { return on.load(); });
                now = view;
                picked = chosen;
                browse = wantedTeams;
                wantedTeams = -1;
            }
            int pause = 900;
            try
            {
                if (browse >= 0) FetchTeams(browse);
                if (now.club.id.empty()) // none chosen yet: only the list of clubs is wanted
                {
                    std::unique_lock<std::mutex> held(lock);
                    wake.wait_for(held, std::chrono::seconds(pause), [] { return poked; });
                    poked = false;
                    continue;
                }
                Football::View before = now;
                bool ok = true, finished = false;
                // Which competitions: every six hours. Their matches and tables: every quarter hour.
                // Nothing yet means the last try failed, so it is not put off.
                if (picked != seen || now.competitions.empty() || GetTickCount64() >= discoverAt)
                {
                    bool all = Discover(now);
                    for (Competition& competition : now.competitions) Table(competition);
                    ok = all || !now.competitions.empty();
                    discoverAt = GetTickCount64() + (all ? 6 * 3600000 : 900000);
                    slowAt = GetTickCount64() + 900000;
                    seen = picked;
                }
                else if (GetTickCount64() >= slowAt)
                {
                    for (Competition& competition : now.competitions)
                    {
                        ok &= Season(competition, now.club.id);
                        Table(competition);
                    }
                    slowAt = GetTickCount64() + 900000;
                }
                ok &= Follow(now);
                // A match that has just ended changes the table.
                for (const Competition& competition : now.competitions)
                    finished |= competition.current.state == L"post" && !competition.current.id.empty();
                if (finished) slowAt = 0;

                {
                    std::lock_guard<std::mutex> held(lock);
                    if (picked == chosen && on)
                    {
                        now.alerts = view.alerts;
                        now.failed = !ok;
                        now.loaded = now.loaded || ok;
                        Goals(before, now);
                        view = now;
                    }
                }
                unsigned long long time = Clock();
                for (const Competition& competition : now.competitions)
                {
                    const Match& match = competition.current;
                    if (Near(match)) pause = std::min(pause, 30);
                    // Not past the next kickoff.
                    else if (match.state == L"pre" && match.kickoff > time)
                        pause = (int)std::min<unsigned long long>(pause, std::max<unsigned long long>(30, (match.kickoff - time) / 10000000));
                }
                if (finished) pause = 30;
                if (!ok) pause = std::min(pause, 60);
            }
            catch (...) { pause = 60; } // the feed changed shape, or sent something odd

            std::unique_lock<std::mutex> held(lock);
            wake.wait_for(held, std::chrono::seconds(pause), [] { return poked; });
            poked = false;
        }
    }

    void Poke()
    {
        poked = true;
        wake.notify_all();
    }
}

int Football::View::Soonest() const
{
    int best = 0;
    unsigned long long when = ~0ull;
    for (int i = 0; i < (int)competitions.size(); i++)
    {
        const Match& match = competitions[i].current;
        if (match.state == L"in") return i;
        if (!match.id.empty() && match.kickoff < when) { best = i; when = match.kickoff; }
    }
    return best;
}

void Football::Start(bool wanted)
{
    on = wanted;
    std::vector<std::wstring> lines;
    if (ReadLines(ClubFile(), lines) && lines.size() >= 4)
    {
        for (int i = 0; i < LeagueCount; i++)
            if (lines[0] == Leagues[i].slug) view.league = i;
        view.club = { lines[1], lines[2] };
        view.alerts = lines[3] == L"1";
    }
    std::thread(Run).detach();
}

void Football::SetOn(bool wanted)
{
    std::lock_guard<std::mutex> held(lock);
    on = wanted;
    news.clear();
    // Fetched afresh, so goals scored while it was off are not told as if they were new.
    view.competitions.clear();
    view.loaded = view.failed = false;
    Poke();
}

Football::View Football::Now()
{
    std::lock_guard<std::mutex> held(lock);
    return view;
}

void Football::Choose(int league, const Team& club)
{
    std::lock_guard<std::mutex> held(lock);
    bool alerts = view.alerts;
    view = View();
    view.league = league;
    view.club = club;
    view.alerts = alerts;
    chosen++;
    Save();
    Poke();
}

void Football::SetAlerts(bool on)
{
    std::lock_guard<std::mutex> held(lock);
    view.alerts = on;
    Save();
}

std::vector<Football::Team> Football::Teams(int league)
{
    std::lock_guard<std::mutex> held(lock);
    auto found = teams.find(league);
    if (found != teams.end()) return found->second;
    if (wantedTeams != league)
    {
        wantedTeams = league;
        Poke();
    }
    return {};
}

bool Football::TakeNews(News& item)
{
    std::lock_guard<std::mutex> held(lock);
    if (news.empty()) return false;
    item = news.front();
    news.pop_front();
    return true;
}
