// Connecting edits a file that is not ours, so everything else in it must stay exactly as it was.
#include "harness.h"

namespace Fake {
    std::wstring program = L"C:\\Apps\\Kento\\bin\\Kento.exe";
    std::wstring Program() { return program; }
}
#define ProgramPath Fake::Program
#include "../src/claude_setup.cpp"
#undef ProgramPath

namespace {
    std::wstring Settings() { return Test::sandbox + L"\\claude\\settings.json"; }
    std::wstring Backup() { return Settings() + L".kento-backup"; }

    void New(const char* text)
    {
        Test::Clear(Test::sandbox + L"\\claude");
        CreateDirectoryW((Test::sandbox + L"\\claude").c_str(), nullptr);
        if (text) CHECK(Test::Put(Settings(), text));
        Fake::program = L"C:\\Apps\\Kento\\bin\\Kento.exe";
        Test::Inside(File());
    }

    // How often each event runs the Kento there is now, and how many hooks there are in all.
    bool Connected(int others)
    {
        std::wstring text;
        Node root;
        if (!Text(Test::Bytes(Settings()), text) || !Tree(text, root)) return false;
        const Node* hooks = Named(root, L"hooks");
        int all = 0;
        for (const Node& event : hooks->inside)
            for (const Node& group : event.inside) all += (int)Named(group, L"hooks")->inside.size();
        for (const wchar_t* name : Events)
        {
            int ours = 0;
            for (const Node& group : Named(*hooks, name)->inside)
                for (const Node& hook : Named(group, L"hooks")->inside)
                    ours += Named(hook, L"command")->text == L"\"C:/Apps/Kento/bin/Kento.exe\" --claude" && Named(hook, L"type")->text == L"command";
            if (ours != 1) return false;
        }
        return all == 4 + others && Look() == State::On && !Exists(Settings() + L".kento-new");
    }

    const char* const Fresh =
        "{\n  \"hooks\": {\n    \"Stop\": [\n      {\n        \"hooks\": [\n          {\n"
        "            \"type\": \"command\",\n            \"command\": \"say \\\"done\\\"\"\n"
        "          }\n        ]\n      }\n    ]\n  },\n  \"model\": \"opus\"\n}\n";

    void NoFile()
    {
        New(nullptr);
        CHECK(Look() == State::Off);
        CHECK(ClaudeSetup::Connect());
        CHECK(Connected(0));
        CHECK(!Exists(Backup()));
        CHECK(ClaudeSetup::Disconnect());
        CHECK(Test::Bytes(Settings()) == "{}\n");
        Test::Clear(Test::sandbox + L"\\claude");
        CHECK(Look() == State::Missing);
        CHECK(!ClaudeSetup::Connect());
        CHECK(!Exists(Test::sandbox + L"\\claude"));
    }

    void EmptyFile()
    {
        for (const char* text : { "", " \r\n", "{}", "{ }", "\xEF\xBB\xBF{}" })
        {
            New(text);
            CHECK(Look() == State::Off);
            CHECK(ClaudeSetup::Connect());
            CHECK(Connected(0));
            CHECK(Test::Bytes(Backup()) == text);
        }
        CHECK(Test::Bytes(Settings()).compare(0, 3, Mark) == 0); // the mark at the start stays
    }

    void OtherHooks()
    {
        const std::string crlf = "{\r\n\t\"b\": [1, 2.50, true, null],\r\n\t\"hooks\": {\r\n\t\t\"PreToolUse\": [ { \"matcher\": \"Bash\", \"hooks\": [ { \"type\": \"command\", \"command\": \"x\" } ] } ]\r\n\t},\r\n\t\"a\": \"\\u00e9 \xC3\xA9 \\\\\"\r\n}";
        for (const std::string& text : { std::string(Fresh), crlf,
                 std::string("{\"model\":\"opus\",\"hooks\":{\"Stop\":[{\"hooks\":[{\"type\":\"command\",\"command\":\"Kento.exe.bat --claude\"}]}]}}") })
        {
            New(text.c_str());
            CHECK(Look() == State::Off);
            CHECK(ClaudeSetup::Connect());
            CHECK(Connected(1));
            CHECK(Test::Bytes(Backup()) == text);
            std::string connected = Test::Bytes(Settings());
            CHECK(ClaudeSetup::Connect());                      // again: nothing to do
            CHECK(Test::Bytes(Settings()) == connected);
            CHECK(ClaudeSetup::Disconnect());
            CHECK(Test::Bytes(Settings()) == text);             // to the letter
            CHECK(Look() == State::Off);
        }
        // Laid out like the rest of the file.
        New(Fresh);
        CHECK(ClaudeSetup::Connect());
        CHECK(Test::Bytes(Settings()).find("\n    ],\n    \"Notification\": [\n      {\n        \"hooks\": [\n          {\n            \"type\": \"command\",\n            \"command\": \"\\\"C:/Apps/Kento/bin/Kento.exe\\\" --claude\"\n          }\n        ]\n      }\n    ],\n") != std::string::npos);
    }

    void Moved()
    {
        New(Fresh);
        CHECK(ClaudeSetup::Connect());
        Fake::program = L"D:\\\u00C9t\u00E9 $1\\Kento\\bin\\Kento.exe";
        CHECK(Look() == State::Moved);
        CHECK(ClaudeSetup::Connect());
        CHECK(Look() == State::On);
        CHECK(Test::Bytes(Settings()).find("C:/Apps") == std::string::npos);
        Fake::program = L"C:\\Apps\\Kento\\bin\\Kento.exe";
        CHECK(ClaudeSetup::Connect());
        CHECK(Connected(1));

        New(Fresh);
        Fake::program = L"C:\\Apps\\Cat.exe"; // renamed
        CHECK(ClaudeSetup::Connect());
        CHECK(Look() == State::On);
        CHECK(ClaudeSetup::Disconnect());
        CHECK(Test::Bytes(Settings()) == Fresh);

        // Written by hand, with backslashes, for one event only, beside somebody else's in the same group.
        New("{\"hooks\": {\"Stop\": [{\"hooks\": [{\"type\": \"command\", \"command\": \"\\\"C:\\\\Old\\\\kento.exe\\\" --claude\"}, {\"type\": \"command\", \"command\": \"mine\"}]}]}}");
        CHECK(Look() == State::Moved);
        CHECK(ClaudeSetup::Connect());
        CHECK(Connected(1));
        CHECK(ClaudeSetup::Disconnect());
        CHECK(Test::Bytes(Settings()) == "{\"hooks\": {\"Stop\": [{\"hooks\": [{\"type\": \"command\", \"command\": \"mine\"}]}]}}");
    }

    void BrokenFile()
    {
        for (const char* text : { "{", "[]", "null", "{\"hooks\": {}", "{\"a\": 1,}", "{\"a\": 1} x", "// note\n{}", "{\"hooks\": []}",
                                  "{\"hooks\": {\"Stop\": {}}}", "{\"a\": \"\xFF\xFE\"}" })
        {
            New(text);
            CHECK(Look() == State::Broken);
            CHECK(!ClaudeSetup::Connect());
            CHECK(Test::Bytes(Settings()) == text);
            CHECK(!Exists(Settings() + L".kento-new"));
        }
        // Held by another program, or not ours to write.
        New(Fresh);
        HANDLE held = CreateFileW(Settings().c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        CHECK(!ClaudeSetup::Connect());
        CloseHandle(held);
        CHECK(Test::Bytes(Settings()) == Fresh);
        SetFileAttributesW(Settings().c_str(), FILE_ATTRIBUTE_READONLY);
        CHECK(!ClaudeSetup::Connect());
        SetFileAttributesW(Settings().c_str(), FILE_ATTRIBUTE_NORMAL);
        CHECK(Test::Bytes(Settings()) == Fresh);
        CHECK(!Exists(Settings() + L".kento-new"));
    }
}

int main()
{
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 2;
    Test::Begin();
    SetEnvironmentVariableW(L"CLAUDE_CONFIG_DIR", (Test::sandbox + L"\\claude").c_str());
    Test::Run("no file", NoFile);
    Test::Run("an empty file", EmptyFile);
    Test::Run("other hooks", OtherHooks);
    Test::Run("an old path", Moved);
    Test::Run("a broken file", BrokenFile);
    Test::End();
    return Test::Result("claude_setup");
}
