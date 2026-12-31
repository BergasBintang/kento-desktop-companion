#include "common.h"
#include <shellscalingapi.h>
#pragma comment(lib, "shcore.lib")

float ScaleAt(HMONITOR monitor)
{
    UINT across = 96, down = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &across, &down))) return 1;
    return down / 96.0f;
}

float ScaleAt(const RECT& place) { return ScaleAt(MonitorFromRect(&place, MONITOR_DEFAULTTONEAREST)); }

std::wstring Widen(const std::string& utf8)
{
    if (utf8.empty()) return L"";
    int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
    std::wstring result(length, 0);
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), &result[0], length);
    return result;
}

std::string Narrow(const std::wstring& text)
{
    if (text.empty()) return "";
    int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    std::string result(length, 0);
    WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &result[0], length, nullptr, nullptr);
    return result;
}

std::wstring Trim(const std::wstring& text)
{
    size_t first = text.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return L"";
    return text.substr(first, text.find_last_not_of(L" \t\r\n") - first + 1);
}

size_t WordStart(const std::wstring& text, size_t caret)
{
    size_t at = std::min(caret, text.size());
    // At the start of a line, only the line break goes.
    if (at >= 2 && text[at - 1] == L'\n' && text[at - 2] == L'\r') return at - 2;
    while (at > 0 && (text[at - 1] == L' ' || text[at - 1] == L'\t')) at--;
    while (at > 0 && !wcschr(L" \t\r\n", text[at - 1])) at--;
    return at;
}

std::wstring DataFolder()
{
    wchar_t local[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    return std::wstring(local) + L"\\Kento";
}

void EnsureDataFolder() { CreateDirectoryW(DataFolder().c_str(), nullptr); }

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

unsigned long long LastWrite(const std::wstring& path)
{
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
    return ((unsigned long long)data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime;
}

bool ReadLines(const std::wstring& path, std::vector<std::wstring>& lines)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    std::string bytes;
    char chunk[4096];
    DWORD got = 0;
    BOOL ok;
    while ((ok = ReadFile(file, chunk, sizeof chunk, &got, nullptr)) && got > 0) bytes.append(chunk, got);
    CloseHandle(file);
    if (!ok) return false;

    if (bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) bytes.erase(0, 3);
    lines.clear();
    for (size_t start = 0; start < bytes.size();)
    {
        size_t end = bytes.find('\n', start);
        if (end == std::string::npos) end = bytes.size();
        std::string line = bytes.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(Widen(line));
        start = end + 1;
    }
    return true;
}

bool WriteLines(const std::wstring& path, const std::vector<std::wstring>& lines)
{
    std::string bytes;
    for (const std::wstring& line : lines) bytes += Narrow(line) + "\r\n";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(file, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(file);
    return ok && written == bytes.size();
}

std::wstring ProgramPath()
{
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}
