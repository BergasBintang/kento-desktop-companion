// What every Claude Code on this PC is doing. Each keeps a small file about itself, which is read here.
// Older versions do not say there what they are doing: for those Claude Code runs "Kento.exe --claude" as
// a hook, and that copy leaves a small note.
#include "watch.h"
#include "claude_setup.h"
#include <map>

namespace {
    typedef std::map<std::wstring, std::wstring> Fields;

    std::wstring Events() { return DataFolder() + L"\\events"; }

    void SkipSpace(const std::wstring& s, size_t& i)
    {
        while (i < s.size() && (s[i] == L' ' || s[i] == L'\t' || s[i] == L'\r' || s[i] == L'\n' || s[i] == L',')) i++;
    }

    // Reads the quoted string starting at i and leaves i just after it.
    bool String(const std::wstring& s, size_t& i, std::wstring& out)
    {
        if (i >= s.size() || s[i] != L'"') return false;
        out.clear();
        for (i++; i < s.size(); i++)
        {
            wchar_t c = s[i];
            if (c == L'"') { i++; return true; }
            if (c != L'\\') { out += c; continue; }
            if (++i >= s.size()) break;
            switch (s[i])
            {
            case L'n': case L'r': case L't': case L'b': case L'f': out += L' '; break;
            case L'u':
                if (i + 4 >= s.size()) return false;
                out += (wchar_t)wcstoul(s.substr(i + 1, 4).c_str(), nullptr, 16);
                i += 4;
                break;
            default: out += s[i];
            }
        }
        return false;
    }

    // The texts and numbers at the top level of one JSON object; lists and objects are skipped.
    bool Parse(const std::wstring& json, Fields& fields)
    {
        size_t i = 0;
        if (!json.empty() && json[0] == 0xFEFF) i++;
        SkipSpace(json, i);
        if (i >= json.size() || json[i++] != L'{') return false;
        for (;;)
        {
            SkipSpace(json, i);
            if (i >= json.size()) return false;
            if (json[i] == L'}') return true;
            std::wstring key, value;
            if (!String(json, i, key)) return false;
            SkipSpace(json, i);
            if (i >= json.size() || json[i++] != L':') return false;
            SkipSpace(json, i);
            if (i >= json.size()) return false;
            if (json[i] == L'"')
            {
                if (!String(json, i, value)) return false;
                // Each note holds one field per line.
                for (wchar_t& c : value) if (c == L'\r' || c == L'\n') c = L' ';
                fields[key] = value;
                continue;
            }
            const size_t from = i;
            for (int depth = 0; i < json.size(); )
            {
                wchar_t c = json[i];
                if (c == L'"') { if (!String(json, i, value)) return false; continue; }
                if (depth == 0 && (c == L',' || c == L'}')) break;
                if (c == L'{' || c == L'[') depth++;
                if (c == L'}' || c == L']') depth--;
                i++;
            }
            if (json[from] != L'{' && json[from] != L'[') fields[key] = Trim(json.substr(from, i - from));
        }
    }

    // The session's title, as shown on its terminal tab. Only the title is taken from the session file.
    std::wstring Title(const std::wstring& path)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return L""; // no title: the folder name is used

        // Titles are written again and again, so the end of the file is enough.
        LARGE_INTEGER size = {}, from = {};
        GetFileSizeEx(file, &size);
        from.QuadPart = std::max<LONGLONG>(0, size.QuadPart - 512 * 1024);
        SetFilePointerEx(file, from, nullptr, FILE_BEGIN);
        std::string tail;
        char chunk[16384];
        DWORD got = 0;
        while (tail.size() < 1024 * 1024 && ReadFile(file, chunk, sizeof chunk, &got, nullptr) && got > 0)
            tail.append(chunk, got);
        CloseHandle(file);

        std::wstring generated, chosen;
        for (size_t start = 0; start < tail.size();)
        {
            size_t end = tail.find('\n', start);
            if (end == std::string::npos) end = tail.size();
            bool ai = tail.compare(start, 18, "{\"type\":\"ai-title\"") == 0;
            bool custom = tail.compare(start, 22, "{\"type\":\"custom-title\"") == 0;
            Fields entry;
            if ((ai || custom) && Parse(Widen(tail.substr(start, end - start)), entry))
                (ai ? generated : chosen) = entry[ai ? L"aiTitle" : L"customTitle"];
            start = end + 1;
        }
        return chosen.empty() ? generated : chosen; // a name you chose wins
    }

    std::wstring FolderName(std::wstring path)
    {
        while (!path.empty() && (path.back() == L'\\' || path.back() == L'/')) path.pop_back();
        size_t slash = path.find_last_of(L"\\/");
        return slash == std::wstring::npos ? path : path.substr(slash + 1);
    }
}

void ClaudeWatch::WriteFromHook()
{
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    std::string bytes;
    char chunk[4096];
    DWORD got = 0;
    while (ReadFile(input, chunk, sizeof chunk, &got, nullptr) && got > 0) bytes.append(chunk, got);

    Fields data;
    if (!Parse(Widen(bytes), data)) return;

    // Only these fields are kept; prompts and replies are never stored.
    std::vector<std::wstring> lines = { data[L"hook_event_name"], data[L"session_id"], data[L"cwd"],
                                        data[L"message"], Title(data[L"transcript_path"]) };
    EnsureDataFolder();
    CreateDirectoryW(Events().c_str(), nullptr);
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    wchar_t name[48];
    swprintf_s(name, L"%020llu-%08lx", ((unsigned long long)now.dwHighDateTime << 32) | now.dwLowDateTime,
               GetCurrentProcessId());
    std::wstring draft = Events() + L"\\" + name + L".tmp";
    if (WriteLines(draft, lines)) MoveFileW(draft.c_str(), (Events() + L"\\" + name + L".txt").c_str());
}

unsigned long long ClaudeWatch::Clock()
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return ((((unsigned long long)now.dwHighDateTime << 32) | now.dwLowDateTime) - 116444736000000000ull) / 10000;
}

namespace {
    // Each running Claude Code keeps a file "sessions\\<process>.json" up to date: its session, name and
    // whether it is busy, waiting for you or idle. That covers terminals, editors and other programs alike.
    struct Live
    {
        unsigned long long written = 0; // of the file as it was last read
        std::wstring status, waitingFor, started;
        ClaudeSession session;
        bool worked = false;            // seen busy: then idle means finished
        bool told = false;              // that it finished, since it was last busy
    };
    std::map<DWORD, Live> live;
    std::map<std::wstring, bool> known; // sessions that such a file told of, so their hooks are not needed
    std::map<DWORD, unsigned long long> gone; // left behind by processes that are no more -> when it was written
    bool looked = false;                // what was already there when Kento started is no news

    // A process that was killed leaves its file, and its number may since belong to another program.
    bool Running(DWORD process, const std::wstring& started)
    {
        HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
        if (!handle) return GetLastError() == ERROR_ACCESS_DENIED;
        FILETIME made = {}, ended = {}, kernel = {}, user = {};
        DWORD code = 0;
        bool known = GetProcessTimes(handle, &made, &ended, &kernel, &user) != FALSE;
        bool running = !GetExitCodeProcess(handle, &code) || code == STILL_ACTIVE;
        CloseHandle(handle);
        if (!running) return false;
        unsigned long long wanted = _wcstoui64(started.c_str(), nullptr, 10);
        unsigned long long is = ((unsigned long long)made.dwHighDateTime << 32) | made.dwLowDateTime;
        const unsigned long long second = 10000000;
        return !known || wanted == 0 || (is < wanted + second && wanted < is + second);
    }

    std::string Bytes(const std::wstring& path)
    {
        std::string bytes;
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return bytes;
        char chunk[8192];
        DWORD got = 0;
        while (bytes.size() < 256 * 1024 && ReadFile(file, chunk, sizeof chunk, &got, nullptr) && got > 0) bytes.append(chunk, got);
        CloseHandle(file);
        return bytes;
    }

    // Reads one file, and says what changed. While it is being written it does not parse: then the last reading stands.
    void Follow(DWORD process, const std::wstring& path, unsigned long long written, std::vector<News>& news)
    {
        auto found = live.find(process);
        if (found != live.end() && found->second.written == written) return;
        auto left = gone.find(process);
        if (left != gone.end() && left->second == written) return;
        Fields data;
        if (!Parse(Widen(Bytes(path)), data) || data[L"sessionId"].empty()) return;

        if (!Running(process, data[L"procStart"])) { gone[process] = written; live.erase(process); return; }
        bool fresh = found == live.end();
        Live& now = live[process];
        if (now.session.id != data[L"sessionId"]) now.worked = now.told = false; // another session in the same window
        std::wstring before = now.status;
        now.written = written;
        now.status = data[L"status"];
        now.waitingFor = data[L"waitingFor"];
        now.started = data[L"procStart"];
        now.session.process = process;
        now.session.id = data[L"sessionId"];
        // A name made up from the folder says less than the folder's own.
        now.session.project = data[L"nameSource"] == L"derived" ? L"" : data[L"name"];
        if (now.session.project.empty()) now.session.project = FolderName(data[L"cwd"]);
        if (now.session.project.empty()) now.session.project = L"Claude Code";
        if (now.status.empty()) return; // an older version, which only says that it runs
        known[now.session.id] = true;
        if (now.status == before) return;

        now.session.since = _wcstoui64(data[L"statusUpdatedAt"].c_str(), nullptr, 10);
        if (now.session.since == 0) now.session.since = ClaudeWatch::Clock();
        bool waiting = now.status == L"waiting", idle = now.status == L"idle";
        now.session.state = waiting ? L"waiting" : idle ? now.worked ? L"finished" : L"idle" : L"working";
        if (waiting && looked)
            news.push_back({ L"waiting", now.session.project, now.waitingFor == L"permission prompt" ? L"Claude needs your permission."
                                                                                                    : L"Claude is waiting for you." });
        if (idle && looked && !fresh && now.worked && !now.told)
        {
            news.push_back({ L"finished", now.session.project, L"Claude has finished." });
        }
        if (idle) now.told = true;
        if (!waiting && !idle) { now.worked = true; now.told = false; }
    }

    void LookAround(std::vector<News>& news)
    {
        const std::wstring folder = ClaudeSetup::Directory() + L"\\sessions\\";
        std::map<DWORD, bool> there;
        WIN32_FIND_DATAW found;
        HANDLE search = FindFirstFileW((folder + L"*.json").c_str(), &found);
        if (search != INVALID_HANDLE_VALUE)
        {
            do
            {
                wchar_t* end = nullptr;
                DWORD process = wcstoul(found.cFileName, &end, 10);
                if (process == 0 || _wcsicmp(end, L".json") != 0) continue;
                // Asked of the file itself: the folder's own listing can lag behind.
                Follow(process, folder + found.cFileName, LastWrite(folder + found.cFileName), news);
                there[process] = true;
            } while (FindNextFileW(search, &found));
            FindClose(search);
        }
        for (auto item = live.begin(); item != live.end();)
            if (there.count(item->first) && Running(item->first, item->second.started)) ++item;
            else item = live.erase(item);
        for (auto item = gone.begin(); item != gone.end();)
            item = there.count(item->first) ? std::next(item) : gone.erase(item);
        looked = true;
    }

    int Urgency(const ClaudeSession& session)
    {
        return session.state == L"waiting" ? 0 : session.state == L"working" ? 1 : session.state == L"finished" ? 2 : 3;
    }
}

std::vector<News> ClaudeWatch::Read(std::vector<ClaudeSession>& sessions)
{
    std::vector<News> news;
    LookAround(news);
    // The notes the hooks leave. Only needed for versions that keep no state in their file.
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((Events() + L"\\*.txt").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE)
    {
        do files.push_back(Events() + L"\\" + found.cFileName); while (FindNextFileW(search, &found));
        FindClose(search);
    }
    std::sort(files.begin(), files.end());

    for (const std::wstring& file : files)
    {
        std::vector<std::wstring> lines;
        if (!ReadLines(file, lines) || !DeleteFileW(file.c_str())) continue;
        if (lines.size() < 4) continue;

        const std::wstring kind = lines[0], id = lines[1], message = lines[3];
        std::wstring project = FolderName(lines[2]);
        if (project.empty()) project = L"Claude Code";
        if (lines.size() > 4 && !lines[4].empty()) project = lines[4];

        if (known.count(id))
        {
            // One that ends as soon as it is done ("claude -p") may never be seen idle.
            for (auto& item : live)
                if (item.second.session.id == id && kind == L"Stop" && !item.second.told)
                {
                    item.second.told = true;
                    news.push_back({ L"finished", item.second.session.project, L"Claude has finished." });
                }
            continue;
        }

        std::wstring before;
        for (size_t i = 0; i < sessions.size(); i++)
            if (sessions[i].id == id)
            {
                before = sessions[i].state;
                sessions.erase(sessions.begin() + i);
                break;
            }
        if (kind == L"SessionEnd") continue;
        ClaudeSession session = { id, project, L"working", Clock() };

        if (kind == L"Stop")
        {
            session.state = L"finished";
            news.push_back({ L"finished", project, L"Claude has finished." });
        }
        else if (kind == L"Notification")
        {
            // The "still waiting for input" reminder after a finish is not news.
            std::wstring lower = message;
            CharLowerBuffW(&lower[0], (DWORD)lower.size());
            bool reminder = before == L"finished" && lower.find(L"waiting for your input") != std::wstring::npos;
            session.state = reminder ? L"finished" : L"waiting";
            if (!reminder) news.push_back({ L"waiting", project, message });
        }
        sessions.insert(sessions.begin(), session);
    }

    // Together: the ones only hooks told of, and every one that is running.
    std::vector<ClaudeSession> all;
    int told = 0;
    for (const ClaudeSession& session : sessions)
        if (session.process == 0 && !known.count(session.id) && ++told <= 3) all.push_back(session);
    for (const auto& item : live)
    {
        ClaudeSession session = item.second.session;
        if (item.second.status.empty())
        {
            session.state = L"running";
            session.since = 0;
            for (size_t i = 0; i < all.size(); i++)
                if (all[i].id == session.id) { session = all[i]; all.erase(all.begin() + i); break; }
        }
        all.push_back(session);
    }
    std::stable_sort(all.begin(), all.end(), [](const ClaudeSession& a, const ClaudeSession& b) {
        return Urgency(a) != Urgency(b) ? Urgency(a) < Urgency(b) : a.since > b.since;
    });
    sessions = all;
    return news;
}
