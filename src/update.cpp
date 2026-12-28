// Looking for, checking and installing a new release. The network work is done on a thread of its own.
#include "update.h"
#include "update_key.h"
#include "version.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <atomic>
#include <mutex>
#include <thread>

namespace {
    // A release holds update.txt (what it is), update.sig (proof it is ours) and the zip.
#ifndef KENTO_UPDATE_BASE
#define KENTO_UPDATE_BASE L"https://github.com/BergasBintang/kento-desktop-companion/releases/"
#endif
    const std::wstring Base = KENTO_UPDATE_BASE;

    struct Release
    {
        std::wstring version, file, sha256;
        unsigned long long size = 0;
        bool helper = false;            // the popup helper changed
        std::vector<std::wstring> notes;
    };

    std::mutex& lock = *new std::mutex;     // never destroyed: the threads outlive main
    Update::State& state = *new Update::State;
    Release& found = *new Release;
    std::atomic<bool> busy{ false }, restart{ false };
    bool news = false;

    std::wstring SettingsFile() { return DataFolder() + L"\\updates.txt"; }

    void Set(Update::Phase phase, const std::wstring& problem = L"")
    {
        std::lock_guard<std::mutex> hold(lock);
        state.phase = phase;
        state.problem = problem;
    }

    // Fetches an address into memory or a file. Returns the HTTP status, 0 when nothing answered.
    DWORD Get(const std::wstring& url, std::string* into, HANDLE file, unsigned long long limit)
    {
        URL_COMPONENTS parts = { sizeof parts };
        wchar_t host[256] = L"", path[2048] = L"";
        parts.lpszHostName = host; parts.dwHostNameLength = 256;
        parts.lpszUrlPath = path; parts.dwUrlPathLength = 2048;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) return 0;

        DWORD status = 0, size = sizeof status;
        HINTERNET session = WinHttpOpen(L"Kento", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
        HINTERNET connection = session ? WinHttpConnect(session, host, parts.nPort, 0) : nullptr;
        HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path, nullptr, nullptr, nullptr,
            parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
        if (request)
        {
            WinHttpSetTimeouts(request, 10000, 10000, 15000, 30000);
            if (WinHttpSendRequest(request, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr) &&
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status,
                                    &size, nullptr) && status == 200)
            {
                char chunk[32768];
                DWORD got = 0, written = 0;
                unsigned long long total = 0;
                BOOL ok;
                while ((ok = WinHttpReadData(request, chunk, sizeof chunk, &got)) && got > 0)
                {
                    total += got;
                    if (total > limit) { ok = FALSE; break; }
                    if (into) into->append(chunk, got);
                    else
                    {
                        if (!WriteFile(file, chunk, got, &written, nullptr) || written != got) { ok = FALSE; break; }
                        std::lock_guard<std::mutex> hold(lock);
                        state.percent = (int)(total * 100 / limit);
                    }
                }
                if (!ok) status = 0;
            }
        }
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
        return status;
    }

    bool Sha256(const void* data, size_t size, unsigned char (&hash)[32])
    {
        return BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)data, (ULONG)size, hash, 32) == 0;
    }

    // True only when the signature over these bytes was made with Kento's release key.
    bool Signed(const std::string& text, const std::string& signature)
    {
        unsigned char hash[32];
        BCRYPT_KEY_HANDLE key = nullptr;
        if (signature.size() != 64 || !Sha256(text.data(), text.size(), hash) ||
            BCryptImportKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
                                (PUCHAR)UpdateKey, sizeof UpdateKey, 0) != 0) return false;
        bool good = BCryptVerifySignature(key, nullptr, hash, 32, (PUCHAR)signature.data(), 64, 0) == 0;
        BCryptDestroyKey(key);
        return good;
    }

    bool Parse(const std::string& text, Release& release)
    {
        std::wstring all = Widen(text);
        for (size_t start = 0; start < all.size();)
        {
            size_t end = all.find(L'\n', start);
            if (end == std::wstring::npos) end = all.size();
            std::wstring line = Trim(all.substr(start, end - start));
            start = end + 1;
            size_t equals = line.find(L'=');
            if (equals == std::wstring::npos) continue;
            std::wstring name = line.substr(0, equals), value = line.substr(equals + 1);
            if (name == L"version") release.version = value;
            else if (name == L"file") release.file = value;
            else if (name == L"sha256") release.sha256 = value;
            else if (name == L"size") release.size = _wcstoui64(value.c_str(), nullptr, 10);
            else if (name == L"helper") release.helper = value == L"1";
            else if (name == L"note" && release.notes.size() < 3) release.notes.push_back(value);
        }
        // The names become part of an address and a path.
        return !release.version.empty() && release.version.find_first_not_of(L"0123456789.") == std::wstring::npos &&
               !release.file.empty() && release.file.find_first_of(L"\\/:\"") == std::wstring::npos &&
               release.sha256.size() == 64 && release.size > 0 && release.size < 50000000;
    }

    bool Newer(const std::wstring& version)
    {
        int a = 0, b = 0, c = 0;
        if (swscanf_s(version.c_str(), L"%d.%d.%d", &a, &b, &c) != 3) return false;
        if (a != KENTO_MAJOR) return a > KENTO_MAJOR;
        if (b != KENTO_MINOR) return b > KENTO_MINOR;
        return c > KENTO_PATCH;
    }

    void Look(bool manual)
    {
        // The automatic check is silent: when it fails, what is shown stays as it was.
        auto fail = [manual](const wchar_t* why) { if (manual) Set(Update::Phase::Failed, why); };
        if (manual) Set(Update::Phase::Checking);
        std::string text, signature;
        DWORD status = Get(Base + L"latest/download/update.txt", &text, nullptr, 20000);
        if (status == 404) return fail(L"No release has been published yet");
        if (status != 200) return fail(L"Could not reach GitHub");
        Release release;
        if (Get(Base + L"latest/download/update.sig", &signature, nullptr, 64) != 200 || !Signed(text, signature))
            return fail(L"The release is not signed by Kento's key");
        if (!Parse(text, release)) return fail(L"The release could not be read");

        std::lock_guard<std::mutex> hold(lock);
        if (!Newer(release.version)) { state.phase = Update::Phase::Current; return; }
        news = news || state.version != release.version;
        found = release;
        state.phase = Update::Phase::Available;
        state.version = release.version;
        state.notes = release.notes;
        state.later = false;
    }

    std::wstring Folder(const std::wstring& path) { return path.substr(0, path.find_last_of(L'\\')); }

    bool Run(std::wstring command, DWORD wait, DWORD* code = nullptr)
    {
        STARTUPINFOW info = { sizeof info };
        PROCESS_INFORMATION process = {};
        if (!CreateProcessW(nullptr, &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &info, &process))
            return false;
        bool done = true;
        if (wait)
        {
            done = WaitForSingleObject(process.hProcess, wait) == WAIT_OBJECT_0;
            if (done && code) GetExitCodeProcess(process.hProcess, code);
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return done;
    }

    // The zip as downloaded must be exactly the one the signed list names.
    bool Matches(const std::wstring& path, const Release& release)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        std::string bytes;
        char chunk[32768];
        DWORD got = 0;
        while (ReadFile(file, chunk, sizeof chunk, &got, nullptr) && got > 0 && bytes.size() <= release.size) bytes.append(chunk, got);
        CloseHandle(file);
        unsigned char hash[32];
        if (bytes.size() != release.size || !Sha256(bytes.data(), bytes.size(), hash)) return false;
        std::wstring hex;
        wchar_t two[3];
        for (unsigned char c : hash) { swprintf_s(two, L"%02x", c); hex += two; }
        return _wcsicmp(hex.c_str(), release.sha256.c_str()) == 0;
    }

    // What a release may replace. The first two are programs; the rest are left alone in a source folder.
    const wchar_t* const Files[] = {
        L"bin\\Kento.exe", L"bin\\KentoHelper.exe", L"helper\\install.ps1", L"helper\\uninstall.ps1",
        L"README.md", L"LICENSE", L"THIRD-PARTY-NOTICES.txt", L"fonts\\OFL.txt",
    };
    const int Programs = 2, FileCount = _countof(Files);

    // Copies a file and sees it safely onto the disk.
    bool CopyWhole(const std::wstring& from, const std::wstring& to)
    {
        if (!CopyFileW(from.c_str(), to.c_str(), FALSE)) return false;
        HANDLE file = CreateFileW(to.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        bool safe = FlushFileBuffers(file) != FALSE;
        CloseHandle(file);
        return safe;
    }

    // Puts the new files in place. Being cut off (a power cut, say) must leave a Kento that starts, so
    // everything slow comes first: each new file is copied beside the old one as ".new". Then they are
    // swapped by renaming, Kento.exe last. A running program cannot be overwritten but can be renamed,
    // so the old file becomes ".old", and is put back if anything goes wrong.
    bool Replace(const std::wstring& staging, const std::wstring& root)
    {
        int count = Exists(root + L"\\.git") ? Programs : FileCount;
        for (int i = 0; i < count; i++)
            if (!Exists(staging + L"\\" + Files[i])) return false;

        CreateDirectoryW((root + L"\\helper").c_str(), nullptr);
        CreateDirectoryW((root + L"\\fonts").c_str(), nullptr);
        auto target = [&root](int i) { return root + L"\\" + Files[i]; };
        bool good = true, aside[FileCount] = {}, placed[FileCount] = {};
        for (int i = 0; good && i < count; i++) good = CopyWhole(staging + L"\\" + Files[i], target(i) + L".new");
        for (int i = count - 1; good && i >= 0; i--)
        {
            if (Exists(target(i)))
                good = aside[i] = MoveFileExW(target(i).c_str(), (target(i) + L".old").c_str(),
                                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
            if (good)
                good = placed[i] = MoveFileExW((target(i) + L".new").c_str(), target(i).c_str(), MOVEFILE_WRITE_THROUGH) != FALSE;
        }
        if (good) return true;

        for (int i = 0; i < count; i++)
        {
            if (aside[i]) MoveFileExW((target(i) + L".old").c_str(), target(i).c_str(), MOVEFILE_REPLACE_EXISTING);
            else if (placed[i]) DeleteFileW(target(i).c_str()); // there was none before
            DeleteFileW((target(i) + L".new").c_str());
        }
        return false;
    }

    void Fetch(Release release)
    {
        auto fail = [](const wchar_t* why) { Set(Update::Phase::Failed, why); };
        std::wstring program = ProgramPath(), bin = Folder(program), root = Folder(bin);
        if (_wcsicmp(bin.substr(root.size()).c_str(), L"\\bin") != 0)
            return fail(L"Kento is not in its bin folder: download by hand");

        std::wstring work = DataFolder() + L"\\update", zip = work + L"\\" + release.file, staging = work + L"\\files";
        EnsureDataFolder();
        CreateDirectoryW(work.c_str(), nullptr);
        wchar_t system[MAX_PATH] = L"";
        GetSystemDirectoryW(system, MAX_PATH);
        Run(std::wstring(system) + L"\\cmd.exe /c rmdir /s /q \"" + staging + L"\"", 30000);
        CreateDirectoryW(staging.c_str(), nullptr);

        HANDLE file = CreateFileW(zip.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return fail(L"Could not save the download");
        DWORD status = Get(Base + L"download/v" + release.version + L"/" + release.file, nullptr, file, release.size);
        CloseHandle(file);
        if (status != 200) return fail(L"The download did not finish");
        if (!Matches(zip, release)) return fail(L"The download does not match the release");

        Set(Update::Phase::Installing);
        DWORD code = 1;
        if (!Run(std::wstring(system) + L"\\tar.exe -xf \"" + zip + L"\" -C \"" + staging + L"\"", 60000, &code) || code != 0)
            return fail(L"Could not unpack the download");
        if (!Replace(staging, root)) return fail(L"Could not replace Kento's files");

        std::wstring again = L"\"" + program + L"\" --updated " + std::to_wstring(GetCurrentProcessId()) +
                             (release.helper ? L" helper" : L"");
        if (!Run(again, 0)) return fail(L"Installed. Start Kento again yourself");
        restart = true;
    }
}

namespace Update {
    bool Automatic()
    {
        std::vector<std::wstring> lines;
        return !ReadLines(SettingsFile(), lines) || lines.empty() || lines[0] != L"0";
    }

    void SetAutomatic(bool on)
    {
        EnsureDataFolder();
        WriteLines(SettingsFile(), { on ? L"1" : L"0" });
    }

    void Start()
    {
        std::thread([] {
            Sleep(8000);
            for (;;)
            {
                if (Automatic() && !busy.exchange(true)) { Look(false); busy = false; }
                Sleep(24 * 60 * 60 * 1000);
            }
        }).detach();
    }

    State Now()
    {
        std::lock_guard<std::mutex> hold(lock);
        return state;
    }

    void Check()
    {
        if (busy.exchange(true)) return;
        Set(Phase::Checking);
        std::thread([] { Look(true); busy = false; }).detach();
    }

    void Install()
    {
        Release release;
        {
            std::lock_guard<std::mutex> hold(lock);
            if (state.phase != Phase::Available || busy.exchange(true)) return;
            release = found;
            state.phase = Phase::Downloading;
            state.percent = 0;
        }
        std::thread([release] { Fetch(release); busy = false; }).detach();
    }

    void Later()
    {
        std::lock_guard<std::mutex> hold(lock);
        state.later = true;
    }

    bool TakeNews(std::wstring& version)
    {
        std::lock_guard<std::mutex> hold(lock);
        if (!news) return false;
        news = false;
        version = state.version;
        return true;
    }

    bool RestartReady() { return restart; }
}
