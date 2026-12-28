// What every test program shares: checks, a private folder to work in, and reading files back.
// Nothing here or in the tests may touch the real Desktop or the real settings.
#pragma once
#include "../src/common.h"
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <map>
#include <thread>

namespace Test {
    inline int failures = 0, checks = 0;
    inline std::wstring sandbox, second; // second: a folder on another disk, for one test

    inline void Check(bool good, const char* what, const char* file, int line)
    {
        checks++;
        if (good) return;
        failures++;
        printf("    FAILED %s (%s:%d)\n", what, strrchr(file, '\\') ? strrchr(file, '\\') + 1 : file, line);
        fflush(stdout);
    }

    // Leaves at once, before anything outside the sandbox can be changed.
    inline void Inside(const std::wstring& path)
    {
        for (const std::wstring& root : { sandbox, second })
            if (!root.empty() && path.size() > root.size() && path.find(L"..") == std::wstring::npos &&
                _wcsnicmp(path.c_str(), (root + L"\\").c_str(), root.size() + 1) == 0) return;
        printf("STOPPED: a path outside the test folder was about to be used: %ls\n", path.c_str());
        fflush(stdout);
        TerminateProcess(GetCurrentProcess(), 2);
    }

    inline bool Put(const std::wstring& path, const std::string& bytes)
    {
        Inside(path);
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        BOOL ok = WriteFile(file, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
        CloseHandle(file);
        return ok && written == bytes.size();
    }

    inline std::string Bytes(const std::wstring& path)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return "<missing>";
        std::string bytes;
        char chunk[65536];
        DWORD got = 0;
        while (ReadFile(file, chunk, sizeof chunk, &got, nullptr) && got > 0) bytes.append(chunk, got);
        CloseHandle(file);
        return bytes;
    }

    inline void Clear(const std::wstring& path)
    {
        Inside(path);
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }

    // A new empty folder under %TEMP%, or under the folder given. Settings go there too.
    inline void Begin(std::wstring base = L"")
    {
        wchar_t temp[MAX_PATH] = L"", whole[MAX_PATH] = L"";
        if (base.empty())
        {
            GetTempPathW(MAX_PATH, temp);
            GetLongPathNameW(temp, whole, MAX_PATH);
            base = whole;
        }
        while (!base.empty() && base.back() == L'\\') base.pop_back();
        static int number = 0;
        sandbox = base + L"\\kento-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++number);
        if (base.size() < 2 || !CreateDirectoryW(sandbox.c_str(), nullptr))
        {
            printf("STOPPED: could not make a test folder\n");
            exit(2);
        }
        CreateDirectoryW((sandbox + L"\\Local").c_str(), nullptr);
        CreateDirectoryW((sandbox + L"\\Local\\Kento").c_str(), nullptr);
        SetEnvironmentVariableW(L"LOCALAPPDATA", (sandbox + L"\\Local").c_str());
        Inside(DataFolder());
    }

    inline void End()
    {
        std::error_code ignored;
        if (sandbox.find(L"\\kento-test-") != std::wstring::npos) std::filesystem::remove_all(sandbox, ignored);
        if (second.find(L"\\kento-test-") != std::wstring::npos) std::filesystem::remove_all(second, ignored);
        sandbox.clear();
        second.clear();
    }

    // The small disk to fill, or nothing. The suites run side by side, so one waits for the other to end.
    inline std::wstring SmallDisk()
    {
        wchar_t disk[MAX_PATH] = L"";
        if (!GetEnvironmentVariableW(L"KENTO_SMALL_DISK", disk, MAX_PATH)) { printf("    skipped: no small disk here\n"); return L""; }
        WaitForSingleObject(CreateMutexW(nullptr, FALSE, L"Kento.SmallDisk"), 120000);
        std::wstring root = disk;
        while (!root.empty() && root.back() == L'\\') root.pop_back();
        return root;
    }

    inline void Run(const char* name, void (*test)())
    {
        printf("  %s\n", name);
        fflush(stdout);
        test();
    }

    inline int Result(const char* name)
    {
        printf("%s: %d checks, %d failed\n", name, checks, failures);
        return failures ? 1 : 0;
    }
}

#define CHECK(condition) Test::Check((condition), #condition, __FILE__, __LINE__)
