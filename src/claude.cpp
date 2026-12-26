// Claude Code runs "Kento.exe --claude" as a hook. That copy leaves a small note; the bar reads it.
#include "watch.h"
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

    // The text values at the top level of one JSON object; anything else is skipped.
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
            for (int depth = 0; i < json.size(); )
            {
                wchar_t c = json[i];
                if (c == L'"') { if (!String(json, i, value)) return false; continue; }
                if (depth == 0 && (c == L',' || c == L'}')) break;
                if (c == L'{' || c == L'[') depth++;
                if (c == L'}' || c == L']') depth--;
                i++;
            }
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

std::vector<News> ClaudeWatch::Read(std::vector<ClaudeSession>& sessions)
{
    std::vector<News> news;
    std::vector<std::wstring> files;
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((Events() + L"\\*.txt").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return news;
    do files.push_back(Events() + L"\\" + found.cFileName); while (FindNextFileW(search, &found));
    FindClose(search);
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

        std::wstring before;
        for (size_t i = 0; i < sessions.size(); i++)
            if (sessions[i].id == id)
            {
                before = sessions[i].state;
                sessions.erase(sessions.begin() + i);
                break;
            }
        if (kind == L"SessionEnd") continue;
        ClaudeSession session = { id, project, L"working", GetTickCount64() };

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
    if (sessions.size() > 3) sessions.resize(3);
    return news;
}
