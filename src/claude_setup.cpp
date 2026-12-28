// The settings are yours: they are changed as text, only where Kento's hooks go, so that everything else
// keeps its place and its formatting. Windows' own JSON reader checks the file before and after.
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include "claude_setup.h"

namespace {
    using ClaudeSetup::State;

    const wchar_t* const Events[] = { L"Notification", L"Stop", L"UserPromptSubmit", L"SessionEnd" };

    using ClaudeSetup::Directory;

    std::wstring File() { return Directory() + L"\\settings.json"; }

    std::wstring Command()
    {
        std::wstring path = ProgramPath();
        std::replace(path.begin(), path.end(), L'\\', L'/');
        return L"\"" + path + L"\" --claude";
    }

    // ---- Where things are in the text ----------------------------------------------------------

    struct Node
    {
        wchar_t kind = 0;               // the first letter: { [ " or that of a number, true, false or null
        size_t start = 0, end = 0;      // of the value itself
        size_t from = 0;                // of the name in front of it, inside an object
        std::wstring name, text;        // text: of a string
        std::vector<Node> inside;
    };

    void Skip(const std::wstring& s, size_t& i)
    {
        while (i < s.size() && (s[i] == L' ' || s[i] == L'\t' || s[i] == L'\r' || s[i] == L'\n')) i++;
    }

    bool String(const std::wstring& s, size_t& i, std::wstring& out)
    {
        if (i >= s.size() || s[i] != L'"') return false;
        for (i++; i < s.size(); i++)
        {
            if (s[i] == L'"') { i++; return true; }
            if (s[i] != L'\\') { out += s[i]; continue; }
            if (++i >= s.size()) return false;
            switch (s[i])
            {
            case L'n': out += L'\n'; break;
            case L'r': out += L'\r'; break;
            case L't': out += L'\t'; break;
            case L'b': out += L'\b'; break;
            case L'f': out += L'\f'; break;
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

    bool Read(const std::wstring& s, size_t& i, Node& node, int depth = 0)
    {
        Skip(s, i);
        if (i >= s.size() || depth > 100) return false;
        node.kind = s[i];
        node.start = node.from = i;
        if (node.kind == L'"')
        {
            if (!String(s, i, node.text)) return false;
        }
        else if (node.kind == L'{' || node.kind == L'[')
        {
            const wchar_t close = node.kind == L'{' ? L'}' : L']';
            i++;
            Skip(s, i);
            while (i < s.size() && s[i] != close)
            {
                Node child;
                size_t from = i;
                if (close == L'}')
                {
                    if (!String(s, i, child.name)) return false;
                    Skip(s, i);
                    if (i >= s.size() || s[i++] != L':') return false;
                }
                if (!Read(s, i, child, depth + 1)) return false;
                child.from = from;
                node.inside.push_back(child);
                Skip(s, i);
                if (i < s.size() && s[i] == L',') { i++; Skip(s, i); }
                else if (i >= s.size() || s[i] != close) return false;
            }
            if (i >= s.size()) return false;
            i++;
        }
        else while (i < s.size() && !wcschr(L" \t\r\n,]}", s[i])) i++;
        node.end = i;
        return node.end > node.start;
    }

    bool Valid(const std::wstring& text)
    {
        try
        {
            winrt::Windows::Data::Json::JsonObject json;
            return winrt::Windows::Data::Json::JsonObject::TryParse(text, json);
        }
        catch (...) { return false; }
    }

    bool Tree(const std::wstring& text, Node& root)
    {
        size_t i = 0;
        root = Node();
        if (!Valid(text) || !Read(text, i, root) || root.kind != L'{') return false;
        Skip(text, i);
        return i == text.size();
    }

    // Of two with the same name the last one counts.
    const Node* Named(const Node& object, const wchar_t* name)
    {
        for (size_t i = object.inside.size(); i-- > 0;)
            if (object.inside[i].name == name) return &object.inside[i];
        return nullptr;
    }

    bool SameCommand(std::wstring a, std::wstring b)
    {
        std::replace(a.begin(), a.end(), L'\\', L'/');
        std::replace(b.begin(), b.end(), L'\\', L'/');
        return _wcsicmp(Trim(a).c_str(), b.c_str()) == 0;
    }

    // Any Kento.exe run with --claude is ours, wherever it is or was. So is this one if it was renamed.
    bool Ours(const Node& hook)
    {
        const Node* command = hook.kind == L'{' ? Named(hook, L"command") : nullptr;
        if (!command || command->kind != L'"') return false;
        std::wstring text = Trim(command->text);
        if (SameCommand(text, Command())) return true;
        const std::wstring end = L" --claude";
        if (text.size() <= end.size() || text.compare(text.size() - end.size(), end.size(), end) != 0) return false;
        std::wstring program = Trim(text.substr(0, text.size() - end.size()));
        if (program.size() > 2 && program.front() == L'"' && program.back() == L'"') program = program.substr(1, program.size() - 2);
        size_t slash = program.find_last_of(L"\\/");
        return _wcsicmp(program.substr(slash == std::wstring::npos ? 0 : slash + 1).c_str(), L"Kento.exe") == 0;
    }

    // ---- Changing the text ---------------------------------------------------------------------

    std::wstring Quoted(const std::wstring& text)
    {
        std::wstring result = L"\"";
        for (wchar_t c : text)
        {
            if (c == L'"' || c == L'\\') result += L'\\';
            result += c;
        }
        return result + L"\"";
    }

    // How the file is laid out, so that what is added looks the same.
    struct Layout { std::wstring line, step; }; // both empty when everything is on one line

    Layout LayoutOf(const std::wstring& text, const Node& root)
    {
        if (root.inside.empty()) return { L"\n", L"  " };
        std::wstring gap = text.substr(root.start + 1, root.inside[0].from - root.start - 1);
        size_t line = gap.rfind(L'\n');
        if (line == std::wstring::npos) return {};
        return { line > 0 && gap[line - 1] == L'\r' ? L"\r\n" : L"\n", gap.substr(line + 1) };
    }

    std::wstring NewLine(const Layout& layout, int depth)
    {
        std::wstring result = layout.line;
        for (int i = 0; i < depth && !layout.line.empty(); i++) result += layout.step;
        return result;
    }

    // Adds something at the end of an object or a list, which is itself that deep.
    void Append(std::wstring& text, const Node& holder, const std::wstring& added, const Layout& layout, int depth)
    {
        if (holder.inside.empty())
            text.replace(holder.start + 1, holder.end - holder.start - 2, NewLine(layout, depth + 1) + added + NewLine(layout, depth));
        else
        {
            size_t end = holder.inside.back().end;
            text.insert(end, L"," + (layout.line.empty() ? std::wstring(L" ") : NewLine(layout, depth + 1)) + added);
        }
    }

    void Remove(std::wstring& text, const Node& holder, size_t which)
    {
        const std::vector<Node>& all = holder.inside;
        size_t start = which > 0 ? all[which - 1].end : all.size() > 1 ? all[0].from : holder.start + 1;
        size_t end = which > 0 ? all[which].end : all.size() > 1 ? all[1].from : holder.end - 1;
        text.erase(start, end - start);
    }

    // One group for an event: { "hooks": [ { "type": "command", "command": ... } ] }, starting that deep.
    std::wstring Group(const Layout& layout, int depth)
    {
        auto line = [&](int more) { return NewLine(layout, depth + more); };
        std::wstring comma = layout.line.empty() ? L", " : L",";
        return L"{" + line(1) + L"\"hooks\": [" + line(2) + L"{" + line(3) + L"\"type\": \"command\"" + comma + line(3) +
               L"\"command\": " + Quoted(Command()) + line(2) + L"}" + line(1) + L"]" + line(0) + L"}";
    }

    // Does the first thing still to be done, and says so; the text is then looked at afresh.
    enum class Work { Done, Changed, Stuck };

    Work ConnectStep(std::wstring& text)
    {
        Node root;
        if (!Tree(text, root)) return Work::Stuck;
        Layout layout = LayoutOf(text, root);
        const Node* hooks = Named(root, L"hooks");
        if (!hooks) { Append(text, root, L"\"hooks\": {}", layout, 0); return Work::Changed; }
        if (hooks->kind != L'{') return Work::Stuck;
        for (const wchar_t* event : Events)
        {
            const Node* groups = Named(*hooks, event);
            if (!groups) { Append(text, *hooks, Quoted(event) + L": []", layout, 1); return Work::Changed; }
            if (groups->kind != L'[') return Work::Stuck;
            bool there = false;
            for (const Node& group : groups->inside)
            {
                const Node* list = group.kind == L'{' ? Named(group, L"hooks") : nullptr;
                if (!list || list->kind != L'[') continue;
                for (const Node& hook : list->inside)
                {
                    if (!Ours(hook)) continue;
                    there = true;
                    const Node* command = Named(hook, L"command");
                    if (SameCommand(command->text, Command())) continue;
                    text.replace(command->start, command->end - command->start, Quoted(Command()));
                    return Work::Changed;
                }
            }
            if (!there) { Append(text, *groups, Group(layout, 3), layout, 2); return Work::Changed; }
        }
        return Work::Done;
    }

    // Takes out one of our hooks, and with it whatever held nothing else.
    Work DisconnectStep(std::wstring& text)
    {
        Node root;
        if (!Tree(text, root)) return Work::Stuck;
        const Node* hooks = Named(root, L"hooks");
        if (!hooks || hooks->kind != L'{') return Work::Done;
        for (size_t e = 0; e < hooks->inside.size(); e++)
        {
            const Node& groups = hooks->inside[e];
            if (groups.kind != L'[') continue;
            for (size_t g = 0; g < groups.inside.size(); g++)
            {
                const Node* list = groups.inside[g].kind == L'{' ? Named(groups.inside[g], L"hooks") : nullptr;
                if (!list || list->kind != L'[') continue;
                for (size_t h = 0; h < list->inside.size(); h++)
                {
                    if (!Ours(list->inside[h])) continue;
                    if (list->inside.size() > 1) Remove(text, *list, h);
                    else if (groups.inside.size() > 1) Remove(text, groups, g);
                    else if (hooks->inside.size() > 1) Remove(text, *hooks, e);
                    else Remove(text, root, hooks - root.inside.data());
                    return Work::Changed;
                }
            }
        }
        return Work::Done;
    }

    Work All(Work (*step)(std::wstring&), std::wstring& text, bool& changed)
    {
        Work work = Work::Changed;
        for (int i = 0; i < 200 && (work = step(text)) == Work::Changed; i++) changed = true;
        return work;
    }

    // ---- The file ------------------------------------------------------------------------------

    // False when it is there but cannot be read.
    bool Load(const std::wstring& path, std::string& bytes, bool& there)
    {
        bytes.clear();
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        there = file != INVALID_HANDLE_VALUE;
        if (!there) return GetLastError() == ERROR_FILE_NOT_FOUND;
        char chunk[16384];
        DWORD got = 0;
        BOOL ok;
        while ((ok = ReadFile(file, chunk, sizeof chunk, &got, nullptr)) && got > 0 && bytes.size() < 8 * 1024 * 1024) bytes.append(chunk, got);
        CloseHandle(file);
        return ok && bytes.size() < 8 * 1024 * 1024;
    }

    const std::string Mark = "\xEF\xBB\xBF"; // some editors start a file with it

    // The text of the settings; an empty file counts as {}. False when it is not what it should be.
    bool Text(const std::string& bytes, std::wstring& text)
    {
        std::string body = bytes.compare(0, 3, Mark) == 0 ? bytes.substr(3) : bytes;
        text = Widen(body);
        if (Narrow(text) != body) return false; // not UTF-8: writing it back would damage it
        if (Trim(text).empty()) text = L"{}\n";
        Node root;
        return Tree(text, root);
    }

    // The settings may be a link to a file kept elsewhere, which is the one to replace.
    std::wstring Real(const std::wstring& path)
    {
        HANDLE file = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return path;
        wchar_t real[2048] = L"";
        DWORD length = GetFinalPathNameByHandleW(file, real, 2048, FILE_NAME_NORMALIZED);
        CloseHandle(file);
        return length > 0 && length < 2048 ? real : path;
    }

    bool Store(const std::wstring& path, const std::string& bytes)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool ok = WriteFile(file, bytes.data(), (DWORD)bytes.size(), &written, nullptr) && written == bytes.size() && FlushFileBuffers(file);
        CloseHandle(file);
        return ok;
    }

    bool Change(Work (*step)(std::wstring&))
    {
        std::wstring path = Real(File()), draft = path + L".kento-new", text;
        std::string before, now;
        bool there = false;
        if (!Exists(Directory()) || !Load(path, before, there) || !Text(before, text)) return false;

        bool changed = false;
        Work work = All(step, text, changed);
        if (work != Work::Done || !Valid(text)) return false;
        if (!changed) return true;

        std::string after = (before.compare(0, 3, Mark) == 0 ? Mark : "") + Narrow(text);
        if (there && !Store(path + L".kento-backup", before)) return false;
        // Claude Code may have saved its settings in the meantime: then this is not the moment.
        bool still = false;
        bool ok = Store(draft, after) && Load(path, now, still) && still == there && now == before;
        if (ok)
            ok = (there ? ReplaceFileW(path.c_str(), draft.c_str(), nullptr, 0, nullptr, nullptr)
                        : MoveFileExW(draft.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) != FALSE;
        if (!ok) DeleteFileW(draft.c_str());
        return ok;
    }

    State Look()
    {
        std::string bytes;
        std::wstring text;
        bool there = false;
        if (!Exists(Directory())) return State::Missing;
        if (!Load(File(), bytes, there) || !Text(bytes, text)) return State::Broken;
        // Tried out to the end on a copy, so that Connect is only offered when it can be done.
        std::wstring connected = text, removed = text;
        bool changed = false;
        Work work = All(ConnectStep, connected, changed);
        if (work != Work::Done) return State::Broken;
        if (!changed) return State::On;
        return DisconnectStep(removed) == Work::Changed ? State::Moved : State::Off;
    }
}

std::wstring ClaudeSetup::Directory()
{
    wchar_t path[1024] = L"";
    if (GetEnvironmentVariableW(L"CLAUDE_CONFIG_DIR", path, 1024) && path[0]) return path;
    GetEnvironmentVariableW(L"USERPROFILE", path, 1024);
    return std::wstring(path) + L"\\.claude";
}

State ClaudeSetup::Now()
{
    // Asked at every drawing, so the file is only read again once it was saved.
    static State state = State::Off;
    static unsigned long long read = ~0ull;
    unsigned long long written = LastWrite(File());
    if (written != read || written == 0) state = Look();
    read = written;
    return state;
}

bool ClaudeSetup::Connect() { return Change(ConnectStep); }
bool ClaudeSetup::Disconnect() { return Change(DisconnectStep); }
