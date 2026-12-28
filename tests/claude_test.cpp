// Which Claude Code sessions are listed, in what state, and what is announced about them.
// The session files are written here the way Claude Code writes them; real processes stand behind them.
#include "harness.h"
#include "../src/claude.cpp"

namespace {
    std::wstring Folder() { return Test::sandbox + L"\\claude\\sessions\\"; }
    std::vector<ClaudeSession> sessions;

    struct Child
    {
        PROCESS_INFORMATION process = {};
        Child()
        {
            std::wstring command = L"\"" + ProgramPath() + L"\" --sleep";
            STARTUPINFOW info = { sizeof info };
            CHECK(CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &process));
        }
        ~Child() { End(); }
        void End()
        {
            if (!process.hProcess) return;
            TerminateProcess(process.hProcess, 0);
            WaitForSingleObject(process.hProcess, 5000);
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            process = {};
        }
        std::string Started() const
        {
            FILETIME made, ended, kernel, user;
            GetProcessTimes(process.hProcess, &made, &ended, &kernel, &user);
            return std::to_string(((unsigned long long)made.dwHighDateTime << 32) | made.dwLowDateTime);
        }
        std::wstring File() const { return Folder() + std::to_wstring(process.dwProcessId) + L".json"; }
        void Says(const std::string& id, const std::string& status, const std::string& more = "", std::string started = "") const
        {
            if (started.empty()) started = Started();
            Sleep(20); // so that the time of writing differs
            CHECK(Test::Put(File(), "{\"pid\":" + std::to_string(process.dwProcessId) + ",\"sessionId\":\"" + id +
                "\",\"cwd\":\"D:\\\\Work\\\\Shop\",\"startedAt\":1798454856547,\"procStart\":\"" + started +
                "\",\"peerFeatures\":[\"a\",\"b}\"],\"kind\":\"interactive\"" + (status.empty() ? "" : ",\"status\":\"" + status +
                "\",\"statusUpdatedAt\":" + std::to_string(ClaudeWatch::Clock() - 120000)) + more + "}"));
        }
    };

    void Hook(const wchar_t* kind, const wchar_t* id, const wchar_t* message = L"")
    {
        static int number = 0;
        CreateDirectoryW(Events().c_str(), nullptr);
        CHECK(WriteLines(Events() + L"\\" + std::to_wstring(1000 + ++number) + L".txt", { kind, id, L"D:\\Work\\Old", message, L"" }));
    }

    // The news of one look, as "kind:title" words.
    std::wstring Look()
    {
        std::wstring all;
        for (const News& item : ClaudeWatch::Read(sessions)) all += item.kind + L":" + item.title + L" ";
        return all;
    }

    std::wstring State(const wchar_t* id)
    {
        std::wstring state;
        for (const ClaudeSession& s : sessions) if (s.id == id) state += s.state + L" ";
        return state;
    }

    void New()
    {
        Test::Clear(Test::sandbox + L"\\claude");
        Test::Clear(Events());
        CreateDirectoryW((Test::sandbox + L"\\claude").c_str(), nullptr);
        CreateDirectoryW(Folder().c_str(), nullptr);
        sessions.clear();
        live.clear();
        known.clear();
        looked = false;
        gone.clear();
    }

    void States()
    {
        New();
        Child one;
        CHECK(Look().empty() && sessions.empty());
        one.Says("a", "busy", ",\"name\":\"Fix login\",\"nameSource\":\"auto\"");
        CHECK(Look().empty());
        CHECK(State(L"a") == L"working " && sessions[0].project == L"Fix login");
        unsigned long long minutes = (ClaudeWatch::Clock() - sessions[0].since) / 60000;
        CHECK(minutes == 2);
        one.Says("a", "waiting", ",\"waitingFor\":\"permission prompt\",\"name\":\"Fix login\"");
        CHECK(Look() == L"waiting:Fix login ");
        CHECK(Look().empty());                                  // told once
        one.Says("a", "busy", ",\"name\":\"Fix login\"");       // you said yes
        CHECK(Look().empty() && State(L"a") == L"working ");
        one.Says("a", "idle", ",\"name\":\"Fix login\"");
        CHECK(Look() == L"finished:Fix login " && State(L"a") == L"finished ");
        one.Says("a", "busy", ",\"name\":\"shop-12\",\"nameSource\":\"derived\"");
        CHECK(Look().empty() && sessions[0].project == L"Shop");
        CHECK(Test::Put(one.File(), "{\"pid\":1,\"sess"));      // half written
        CHECK(Look().empty() && State(L"a") == L"working ");
        one.Says("b", "idle");                                  // /clear: another session in the same window
        CHECK(Look().empty() && State(L"a").empty() && State(L"b") == L"idle ");
        DeleteFileW(one.File().c_str());
        CHECK(Look().empty() && sessions.empty());
    }

    void WhatWasThere()
    {
        New();
        Child one, two;
        one.Says("a", "waiting");
        two.Says("b", "idle");
        Hook(L"Stop", L"b");                                    // from before Kento started
        CHECK(Look().empty());
        CHECK(State(L"a") == L"waiting " && State(L"b") == L"idle ");
        CHECK(sessions.size() == 2 && sessions[0].id == L"a");  // the one that needs you is first
    }

    void Everyone()
    {
        New();
        std::vector<std::unique_ptr<Child>> many;
        for (int i = 0; i < 8; i++)
        {
            many.push_back(std::make_unique<Child>());
            many.back()->Says("s" + std::to_string(i), i == 5 ? "waiting" : i == 6 ? "idle" : "busy");
        }
        Look();
        CHECK(sessions.size() == 8 && sessions[0].id == L"s5" && sessions[7].id == L"s6");
        many[2]->End();                                         // killed: its file stays behind
        CHECK(Exists(Folder()) && Look().empty());
        CHECK(sessions.size() == 7 && State(L"s2").empty());
        // The number of a process that is gone now belongs to another program.
        many[3]->Says("ghost", "waiting", "", "129000000000000000");
        for (int i = 0; i < 3; i++) CHECK(Look().empty());      // nor does it ask for you, again and again
        CHECK(sessions.size() == 6 && State(L"ghost").empty());
        CHECK(Test::Put(Folder() + L"notes.json", "{}") && Test::Put(Folder() + L"99.key", "x") && Test::Put(Folder() + L"0.json", "{}"));
        Look();
        CHECK(sessions.size() == 6);
    }

    void Hooks()
    {
        New();
        Child one;
        Look();
        one.Says("a", "busy");
        Look();
        Hook(L"Notification", L"a", L"Claude needs your permission");
        CHECK(Look().empty());                                  // its own file says so already
        Hook(L"Stop", L"a");
        CHECK(Look() == L"finished:Shop ");
        one.Says("a", "idle");
        CHECK(Look().empty());                                  // not twice
        Hook(L"SessionEnd", L"a");
        CHECK(Look().empty() && State(L"a") == L"finished ");

        // An older version: its file has no state, or there is none at all.
        Child old;
        old.Says("o", "");
        CHECK(Look().empty() && State(L"o") == L"running ");
        Hook(L"UserPromptSubmit", L"o");
        CHECK(Look().empty() && State(L"o") == L"working ");
        Hook(L"Notification", L"o", L"Claude needs your permission");
        CHECK(Look() == L"waiting:Old " && State(L"o") == L"waiting ");
        CHECK(Look().empty() && State(L"o") == L"waiting ");
        Hook(L"Stop", L"none");
        CHECK(Look() == L"finished:Old " && State(L"none") == L"finished ");
        Hook(L"SessionEnd", L"none");
        CHECK(Look().empty() && State(L"none").empty());
    }
}

int wmain(int count, wchar_t** words)
{
    if (count == 2 && wcscmp(words[1], L"--sleep") == 0) { Sleep(60000); return 0; }
    Test::Begin();
    SetEnvironmentVariableW(L"CLAUDE_CONFIG_DIR", (Test::sandbox + L"\\claude").c_str());
    Test::Run("states", States);
    Test::Run("what was there before Kento", WhatWasThere);
    Test::Run("every session, and only running ones", Everyone);
    Test::Run("hooks beside the files", Hooks);
    Test::End();
    return Test::Result("claude");
}
