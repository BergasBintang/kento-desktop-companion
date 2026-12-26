// Updates: asks GitHub whether a newer Kento has been released. Nothing is installed without your yes,
// and only a release signed with Kento's own key is accepted.
#pragma once
#include "common.h"

namespace Update {
    enum class Phase { Idle, Checking, Current, Available, Downloading, Installing, Failed };
    struct State
    {
        Phase phase = Phase::Idle;
        std::wstring version;               // the newer one
        std::vector<std::wstring> notes;    // a few lines about it
        std::wstring problem;
        int percent = 0;                    // of the download
        bool later = false;                 // "Later" was chosen
    };

    void Start();                       // looks shortly after starting, then once a day
    State Now();
    void Check();                       // "Check now": reports problems, which the automatic check does not
    void Install();                     // download, check the signature, replace, start again
    void Later();
    bool Automatic();
    void SetAutomatic(bool on);
    bool TakeNews(std::wstring& version); // a version not announced yet
    bool RestartReady();                // the new version has been started: time to leave
}
