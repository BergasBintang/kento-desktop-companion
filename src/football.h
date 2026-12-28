// One football club: its match, its place in the table and its goals (football.cpp).
// The figures come from ESPN's public feed, which needs no account and is not officially supported.
#pragma once
#include "watch.h"

namespace Football {
    struct League { const wchar_t* slug; const wchar_t* name; };
    const int LeagueCount = 8;
    extern const League Leagues[LeagueCount];

    struct Team { std::wstring id, name; };
    struct Match
    {
        std::wstring id, home, away, homeId, state, clock;  // state: "pre", "in" or "post"
        std::wstring when;                                  // kickoff, in this PC's time
        unsigned long long kickoff = 0;                     // UTC, as a FILETIME
        int homeGoals = 0, awayGoals = 0;
    };
    struct Row { std::wstring id, name; int rank = 0, played = 0, difference = 0, points = 0; };
    struct Goal { std::wstring teamId, who, minute; };
    // The league, or a cup the club is playing in this season.
    struct Competition
    {
        std::wstring slug, name;            // the name is short, to fit a button
        Match current, last;                // live or next, and the latest result; no id when unknown
        std::vector<Match> matches;         // every one of the season's, oldest first
        std::vector<Row> table;             // empty for a knockout
        std::vector<Goal> goals;            // of the match named by goalsOf
        std::wstring goalsOf;
    };
    struct View
    {
        int league = 0;
        Team club;
        bool alerts = true, loaded = false, failed = false;
        std::vector<Competition> competitions;
        int Soonest() const;            // the one being played, or else the one with the next kickoff
    };

    void Start(bool on);
    void SetOn(bool on);                    // off: nothing is fetched and no goals are told
    View Now();
    void Choose(int league, const Team& club);
    void SetAlerts(bool on);
    std::vector<Team> Teams(int league);    // empty until fetched; asking fetches it
    bool TakeNews(News& news);              // goals
}
