// Connecting Kento to Claude Code: four hooks in Claude Code's own settings.json (claude_setup.cpp).
#pragma once
#include "common.h"

namespace ClaudeSetup {
    enum class State
    {
        Missing,                        // Claude Code has no settings folder here
        Off,
        Moved,                          // connected to a Kento somewhere else, or only partly
        On,
        Broken                          // its settings cannot be read, so they are left alone
    };
    State Now();
    std::wstring Directory();           // where Claude Code keeps its settings
    // False when nothing was changed. The file as it was is kept beside it as settings.json.kento-backup.
    bool Connect();                     // adds the hooks, or corrects their path
    bool Disconnect();                  // takes out Kento's own hooks and nothing else
}
