// The Football tab: the club's match and its place in the table, and picking another club.
#include "island.h"
#include "football.h"

namespace {
    const int PickRows = 5;
    RectF Area(const Rect& r) { return RectF((float)r.X, (float)r.Y, (float)r.Width, (float)r.Height); }
}

Rect Island::ClubButton() const { return Box(Inner - 56, 76, 56, 20); }
Rect Island::GoalButton() const { return Box(Inner - 136, 76, 76, 20); }
Rect Island::LeagueArrow(bool next) const { return Box(next ? Inner - 88.0f : 0.0f, 76, 24, 20); }
Rect Island::TeamSlot(int i) const { return Box(i % 2 * Inner / 2, 104.0f + i / 2 * 26, Inner / 2 - 4, 22); }

Rect Island::CupButton(int i, int count) const
{
    float width = (Inner + 4) / std::max(count, 1);
    return Box(i * width, 100, width - 4, 19);
}

void Island::DrawFootball(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u;
    auto pill = [&](const Rect& button, const std::wstring& text, bool chosen) {
        Fill(g, button, 10, Fade(Palette::Cream, chosen ? alpha : alpha / 14));
        Text(g, text, 9.5f, true, Area(button), (int)(alpha * (chosen ? 1 : 0.75f)), StringAlignmentCenter,
             chosen ? Palette::Body : Palette::Cream);
    };
    auto line = [&](float y, float height, const std::wstring& text, float size, bool bold, float shade,
                    const Color& colour = Palette::Cream) {
        Text(g, text, size, bold, RectF(left, y * u, width, height * u), (int)(alpha * shade), StringAlignmentCenter, colour);
    };
    Football::View now = Football::Now();

    if (picking)
    {
        pill(LeagueArrow(false), L"\u2039", false);
        Text(g, Football::Leagues[browsing].name, 11.5f, true, Area(Box(26, 76, Inner - 116, 20)), alpha,
             StringAlignmentCenter);
        pill(LeagueArrow(true), L"\u203A", false);
        pill(ClubButton(), L"Cancel", false);
        std::vector<Football::Team> teams = Football::Teams(browsing);
        if (teams.empty()) line(140, 30, L"Fetching the clubs...", 11.5f, false, 0.5f);
        for (int i = 0; i < PickRows * 2 && teamTop * 2 + i < (int)teams.size(); i++)
        {
            const Football::Team& team = teams[teamTop * 2 + i];
            pill(TeamSlot(i), team.name, browsing == now.league && team.id == now.club.id);
        }
        return;
    }

    if (now.club.id.empty())
    {
        pill(ClubButton(), L"Choose", false);
        line(130, 30, L"Choose your club", 12, false, 0.6f);
        return;
    }

    Text(g, now.club.name, 13, true, RectF(left, 76 * u, width - 140 * u, 20 * u), alpha, StringAlignmentNear);
    pill(GoalButton(), now.alerts ? L"Goal alerts on" : L"Goal alerts off", false);
    pill(ClubButton(), L"Change", false);
    if (!now.loaded)
    {
        line(130, 30, now.failed ? L"Could not reach the scores" : L"Fetching...", 11.5f, false, 0.5f);
        return;
    }

    if (now.competitions.empty())
    {
        line(130, 30, L"No matches found", 11.5f, false, 0.6f);
        return;
    }

    int count = (int)now.competitions.size();
    int shown = competition >= 0 && competition < count ? competition : now.Soonest();
    for (int i = 0; i < count; i++) pill(CupButton(i, count), now.competitions[i].name, i == shown);
    const Football::Competition& cup = now.competitions[shown];

    // The match being played or coming up; after the last one, its result.
    const Football::Match& match = cup.current.id.empty() ? cup.last : cup.current;
    if (match.id.empty())
    {
        line(130, 24, L"No match scheduled", 12, false, 0.6f);
        return;
    }
    bool live = match.state == L"in", played = live || match.state == L"post";
    std::wstring when = live ? L"LIVE  " + match.clock : played ? L"Full time" : L"Next  \u00B7  " + match.when;
    line(123, 14, when, 10, live, live ? 1.0f : 0.6f, live ? Palette::Good : Palette::Cream);
    std::wstring middle = played ? std::to_wstring(match.homeGoals) + L" - " + std::to_wstring(match.awayGoals) : L"v";
    Text(g, match.home, 13, true, Area(Box(0, 139, Inner / 2 - 30, 22)), alpha, StringAlignmentFar);
    Text(g, middle, 17, true, Area(Box(Inner / 2 - 30, 139, 60, 22)), alpha, StringAlignmentCenter);
    Text(g, match.away, 13, true, Area(Box(Inner / 2 + 30, 139, Inner / 2 - 30, 22)), alpha, StringAlignmentNear);

    if (!played)
    {
        const Football::Match& last = cup.last;
        if (!last.id.empty())
            line(167, 14, L"Last: " + last.home + L" " + std::to_wstring(last.homeGoals) + L" - " +
                              std::to_wstring(last.awayGoals) + L" " + last.away, 9.5f, false, 0.55f);
        return;
    }
    // Scorers under their own side, the latest three of each.
    if (cup.goalsOf != match.id) return;
    for (int side = 0; side < 2; side++)
    {
        std::vector<std::wstring> names;
        for (const Football::Goal& goal : cup.goals)
            if ((goal.teamId == match.homeId) == (side == 0)) names.push_back(goal.who + L" " + goal.minute);
        int first = std::max(0, (int)names.size() - 3);
        for (int i = first; i < (int)names.size(); i++)
            Text(g, names[i], 9.5f, false,
                 Area(Box(side ? Inner / 2 + 30 : 0, 163.0f + (i - first) * 14, Inner / 2 - 30, 14)), (int)(alpha * 0.65f),
                 side ? StringAlignmentNear : StringAlignmentFar);
    }
}

void Island::ClickFootball(POINT at)
{
    Football::View now = Football::Now();
    if (ClubButton().Contains(at.x, at.y))
    {
        picking = !picking;
        browsing = now.league;
        teamTop = teamWheel = 0;
    }
    else if (!picking)
    {
        if (!now.club.id.empty() && GoalButton().Contains(at.x, at.y)) Football::SetAlerts(!now.alerts);
        int count = (int)now.competitions.size();
        for (int i = 0; i < count; i++)
            if (CupButton(i, count).Contains(at.x, at.y)) competition = i;
    }
    else if (LeagueArrow(false).Contains(at.x, at.y) || LeagueArrow(true).Contains(at.x, at.y))
    {
        int way = LeagueArrow(true).Contains(at.x, at.y) ? 1 : -1;
        browsing = (browsing + way + Football::LeagueCount) % Football::LeagueCount;
        teamTop = teamWheel = 0;
    }
    else
    {
        std::vector<Football::Team> teams = Football::Teams(browsing);
        for (int i = 0; i < PickRows * 2 && teamTop * 2 + i < (int)teams.size(); i++)
            if (TeamSlot(i).Contains(at.x, at.y))
            {
                Football::Choose(browsing, teams[teamTop * 2 + i]);
                picking = false;
                competition = -1;
                break;
            }
    }
    Render();
}

void Island::ScrollTeams(int wheel)
{
    teamWheel += wheel;
    int rows = teamWheel / WHEEL_DELTA;
    if (rows == 0) return;
    teamWheel -= rows * WHEEL_DELTA;
    int last = std::max(0, ((int)Football::Teams(browsing).size() + 1) / 2 - PickRows);
    teamTop = std::max(0, std::min(last, teamTop - rows));
    Render();
}
