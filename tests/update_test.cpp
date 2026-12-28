// The updater replaces Kento's own files. Whatever goes wrong, a whole Kento.exe must be left.
#include "harness.h"
#include <bcrypt.h>

// A key made for this run stands in for the release key.
#define UpdateKey ReleaseKey
#include "../src/update_key.h"
#undef UpdateKey
static unsigned char UpdateKey[72];

namespace Fake {
    int step = 0, failAt = 0, killAt = 0;

    // True when this step should fail. When it is the one to be killed at, it does not come back.
    bool Stop(const wchar_t* halfOf = nullptr, const wchar_t* to = nullptr)
    {
        step++;
        bool fail = step == failAt, kill = step == killAt;
        if ((fail || kill) && halfOf)
        {
            std::string bytes = Test::Bytes(halfOf);
            Test::Put(to, bytes.substr(0, bytes.size() / 2));
        }
        if (kill) TerminateProcess(GetCurrentProcess(), 77);
        if (fail) SetLastError(ERROR_ACCESS_DENIED);
        return fail;
    }
    BOOL Move(const wchar_t* from, const wchar_t* to, DWORD flags)
    {
        Test::Inside(from);
        Test::Inside(to);
        return Stop() ? FALSE : MoveFileExW(from, to, flags);
    }
    BOOL Copy(const wchar_t* from, const wchar_t* to, BOOL keep)
    {
        Test::Inside(from);
        Test::Inside(to);
        return Stop(from, to) ? FALSE : CopyFileW(from, to, keep);
    }
    BOOL Delete(const wchar_t* path)
    {
        Test::Inside(path);
        return Stop() ? FALSE : DeleteFileW(path);
    }
    BOOL Directory(const wchar_t* path, SECURITY_ATTRIBUTES* rights)
    {
        Test::Inside(path);
        return Stop() ? FALSE : CreateDirectoryW(path, rights);
    }
}

#define MoveFileExW Fake::Move
#define CopyFileW Fake::Copy
#define DeleteFileW Fake::Delete
#define CreateDirectoryW Fake::Directory
#include "../src/update.cpp"
#undef MoveFileExW
#undef CopyFileW
#undef DeleteFileW
#undef CreateDirectoryW

namespace {
    std::string Old(int i) { return "old " + std::to_string(i) + std::string(5000, 'o'); }
    std::string New(int i) { return "new " + std::to_string(i) + std::string(9000, 'n'); }
    std::wstring Root() { return Test::sandbox + L"\\Kento"; }
    std::wstring Staging() { return Test::sandbox + L"\\staging"; }

    // An installed Kento and an unpacked release. Without the helper when it was never there.
    void Install(bool helper = true)
    {
        Test::Clear(Root());
        Test::Clear(Staging());
        for (const std::wstring& top : { Root(), Staging() })
            for (const wchar_t* inner : { L"", L"\\bin", L"\\helper", L"\\fonts" }) CreateDirectoryW((top + inner).c_str(), nullptr);
        for (int i = 0; i < FileCount; i++)
        {
            if (i != 1 || helper) Test::Put(Root() + L"\\" + Files[i], Old(i));
            Test::Put(Staging() + L"\\" + Files[i], New(i));
        }
        Fake::step = Fake::failAt = Fake::killAt = 0;
    }

    bool All(std::string (*which)(int), int count = FileCount)
    {
        for (int i = 0; i < count; i++)
            if (Test::Bytes(Root() + L"\\" + Files[i]) != which(i)) return false;
        return true;
    }

    bool Leftovers(const wchar_t* ending)
    {
        for (const wchar_t* name : Files)
            if (Exists(Root() + L"\\" + name + ending)) return true;
        return false;
    }

    DWORD Child(int killAt)
    {
        std::wstring command = L"\"" + ProgramPath() + L"\" --replace " + std::to_wstring(killAt) + L" \"" + Test::sandbox + L"\"";
        DWORD code = 999;
        CHECK(Run(command, 60000, &code));
        return code;
    }

    // ---- Tests ----

    void Versions()
    {
        auto version = [](int a, int b, int c) {
            return std::to_wstring(KENTO_MAJOR + a) + L"." + std::to_wstring(KENTO_MINOR + b) + L"." + std::to_wstring(KENTO_PATCH + c);
        };
        CHECK(!Newer(version(0, 0, 0)));
        CHECK(Newer(version(0, 0, 1)));
        CHECK(Newer(version(0, 0, 10)));
        CHECK(Newer(version(0, 1, -KENTO_PATCH)));
        CHECK(Newer(version(1, -KENTO_MINOR, -KENTO_PATCH)));
        CHECK(!Newer(version(0, -1, 50)));
        CHECK(!Newer(version(0, 0, -1)));
        for (const wchar_t* bad : { L"", L"9", L"9.9", L"new", L"...", L"v9.9.9" }) CHECK(!Newer(bad));
    }

    void Lists()
    {
        const std::string hash(64, 'a');
        const std::string good = "version=9.8.7\nfile=Kento.zip\nsha256=" + hash + "\nsize=1000\nhelper=1\nnote=one\nnote=two\nnote=three\nnote=four\n";
        Release release;
        CHECK(Parse(good, release));
        CHECK(release.version == L"9.8.7" && release.file == L"Kento.zip" && release.size == 1000 && release.helper);
        CHECK(release.notes.size() == 3);
        auto broken = [&](const std::string& from, const std::string& to) {
            std::string text = good;
            text.replace(text.find(from), from.size(), to);
            Release none;
            return !Parse(text, none);
        };
        Release none;
        CHECK(!Parse("", none));
        CHECK(!Parse("\n\n===\n=", none));
        CHECK(!Parse(std::string("\0\xFF\xFE garbage", 11), none));
        CHECK(broken("version=9.8.7", ""));
        CHECK(broken("version=9.8.7", "version=../9"));
        CHECK(broken("version=9.8.7", "version=9.8.7/x"));
        CHECK(broken("file=Kento.zip", "file=..\\Kento.zip"));
        CHECK(broken("file=Kento.zip", "file=a/b.zip"));
        CHECK(broken("file=Kento.zip", "file=C:x.zip"));
        CHECK(broken("file=Kento.zip", "file=a\" & calc \".zip"));
        CHECK(broken("sha256=a", "sha256="));
        CHECK(broken("size=1000", "size=0"));
        CHECK(broken("size=1000", "size=-1"));
        CHECK(broken("size=1000", "size=50000000"));
        CHECK(broken("size=1000", "size=lots"));
    }

    void Signatures()
    {
        BCRYPT_KEY_HANDLE key = nullptr;
        CHECK(BCryptGenerateKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE, &key, 256, 0) == 0);
        CHECK(BCryptFinalizeKeyPair(key, 0) == 0);
        ULONG size = 0;
        CHECK(BCryptExportKey(key, nullptr, BCRYPT_ECCPUBLIC_BLOB, UpdateKey, sizeof UpdateKey, &size, 0) == 0 && size == 72);
        const std::string text = "version=9.9.9\n";
        unsigned char hash[32];
        CHECK(Sha256(text.data(), text.size(), hash));
        std::string signature(64, 0);
        CHECK(BCryptSignHash(key, nullptr, hash, 32, (PUCHAR)&signature[0], 64, &size, 0) == 0);
        CHECK(Signed(text, signature));
        CHECK(!Signed(text + " ", signature));
        CHECK(!Signed("", signature));
        CHECK(!Signed(text, ""));
        CHECK(!Signed(text, signature.substr(0, 63)));
        CHECK(!Signed(text, signature + "x"));
        CHECK(!Signed(text, std::string(64, 0)));
        std::string changed = signature;
        changed[10] ^= 1;
        CHECK(!Signed(text, changed));
        memcpy(UpdateKey, ReleaseKey, sizeof UpdateKey);
        CHECK(!Signed(text, signature)); // signed by somebody else
        BCryptDestroyKey(key);
    }

    void Downloads()
    {
        std::wstring zip = Test::sandbox + L"\\a.zip";
        Release release;
        release.sha256 = L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"; // of "abc"
        release.size = 3;
        CHECK(!Matches(zip, release));
        CHECK(Test::Put(zip, "abc"));
        CHECK(Matches(zip, release));
        CHECK(Test::Put(zip, "abd"));
        CHECK(!Matches(zip, release));
        CHECK(Test::Put(zip, "ab"));
        CHECK(!Matches(zip, release));
        CHECK(Test::Put(zip, "abcd"));
        CHECK(!Matches(zip, release));
        CHECK(Test::Put(zip, "abc"));
        release.size = 4;
        CHECK(!Matches(zip, release));
    }

    void Replacing()
    {
        Install();
        CHECK(Replace(Staging(), Root()));
        CHECK(All(New));
        CHECK(!Leftovers(L".new"));

        Install(false); // the helper was not there before
        CHECK(Replace(Staging(), Root()));
        CHECK(All(New));

        Install(); // a source folder keeps its own texts
        CreateDirectoryW((Root() + L"\\.git").c_str(), nullptr);
        CHECK(Replace(Staging(), Root()));
        CHECK(All(New, Programs));
        CHECK(Test::Bytes(Root() + L"\\README.md") == Old(4));

        Install(); // a release with a file missing changes nothing
        DeleteFileW((Staging() + L"\\LICENSE").c_str());
        CHECK(!Replace(Staging(), Root()));
        CHECK(All(Old));

        Install(); // leftovers of an update that was cut off are no hindrance
        for (const wchar_t* name : Files)
            for (const wchar_t* ending : { L".new", L".old" }) Test::Put(Root() + L"\\" + name + ending, "junk");
        CHECK(Replace(Staging(), Root()));
        CHECK(All(New));
        CHECK(!Leftovers(L".new"));
    }

    void FailingAnywhere()
    {
        for (bool helper : { true, false })
        {
            int wrong = 0, left = 0, at = 1;
            for (;; at++)
            {
                Install(helper);
                Fake::failAt = at;
                bool replaced = Replace(Staging(), Root());
                bool reached = Fake::step >= at;
                Fake::failAt = 0;
                if (!reached) break;
                bool whole = replaced;
                for (int i = 0; i < FileCount; i++)
                {
                    std::string expected = replaced ? New(i) : i == 1 && !helper ? "<missing>" : Old(i);
                    whole = Test::Bytes(Root() + L"\\" + Files[i]) == expected && (i == 0 || whole);
                }
                wrong += !whole;
                left += Leftovers(L".new") || (!replaced && Leftovers(L".old"));
            }
            CHECK(at > FileCount);
            CHECK(wrong == 0);
            CHECK(left == 0);
        }
    }

    // A file another program holds, rather than a made-up failure.
    void InUse()
    {
        for (int i = 0; i < FileCount; i++)
        {
            Install();
            HANDLE held = CreateFileW((Root() + L"\\" + Files[i]).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            CHECK(!Replace(Staging(), Root()));
            CloseHandle(held);
            CHECK(All(Old));
            CHECK(!Leftovers(L".new") && !Leftovers(L".old"));
        }
    }

    // Killed at every step. Between two renames only Kento.exe.old is left: the one step where this is allowed.
    void KilledAnywhere()
    {
        int broken = 0, between = 0, at = 1;
        for (;; at++)
        {
            Install();
            DWORD code = Child(at);
            if (code == 0) break;
            CHECK(code == 77);
            if (code != 77) break;
            std::wstring program = Root() + L"\\" + Files[0];
            std::string now = Test::Bytes(program);
            if (now == Old(0) || now == New(0)) continue;
            if (now == "<missing>" && Test::Bytes(program + L".old") == Old(0)) between++;
            else broken++;
        }
        CHECK(at > FileCount);
        CHECK(broken == 0);
        CHECK(between <= 1);
        CHECK(All(New)); // the last one ran to the end
    }

    void FullDisk()
    {
        std::wstring disk = Test::SmallDisk();
        if (disk.empty()) return;
        Test::End();
        Test::Begin(disk);
        Install();
        std::wstring filler = Test::sandbox + L"\\filler.bin";
        HANDLE file = CreateFileW(filler.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        std::string block(65536, 'f');
        for (DWORD size = 65536; size >= 512; size /= 2)
        {
            DWORD written = 0;
            while (WriteFile(file, block.data(), size, &written, nullptr) && written == size) {}
        }
        CloseHandle(file);
        CHECK(!Replace(Staging(), Root()));
        CHECK(All(Old));
        CHECK(!Leftovers(L".new") && !Leftovers(L".old"));
    }
}

int wmain(int count, wchar_t** words)
{
    if (count == 4 && wcscmp(words[1], L"--replace") == 0)
    {
        Test::sandbox = words[3];
        Fake::killAt = _wtoi(words[2]);
        return Replace(Staging(), Root()) ? 0 : 1;
    }
    Test::Begin();
    Test::Run("version numbers", Versions);
    Test::Run("release lists", Lists);
    Test::Run("signatures", Signatures);
    Test::Run("downloads", Downloads);
    Test::Run("replacing files", Replacing);
    Test::Run("a failure at every step", FailingAnywhere);
    Test::Run("files in use", InUse);
    Test::Run("killed at every step", KilledAnywhere);
    Test::Run("a full disk", FullDisk);
    Test::End();
    return Test::Result("update");
}
