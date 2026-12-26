#include "editor.h"
#include "watch.h"
#include <winhttp.h>

namespace {
    std::wstring Clipboard(HWND window)
    {
        std::wstring result;
        if (!OpenClipboard(window)) return result;
        if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
            if (const wchar_t* text = (const wchar_t*)GlobalLock(data))
            {
                result = text;
                GlobalUnlock(data);
            }
        CloseClipboard();
        return result;
    }

    // The host of a web address, or empty when it is not one.
    std::wstring Host(const std::wstring& address)
    {
        wchar_t host[256] = L"";
        URL_COMPONENTS parts = { sizeof parts };
        parts.lpszHostName = host;
        parts.dwHostNameLength = 256;
        if (!WinHttpCrackUrl(address.c_str(), 0, 0, &parts)) return L"";
        std::wstring result = host;
        return result.find(L' ') == std::wstring::npos ? result : L"";
    }
}

void SiteDraft::Load()
{
    *this = SiteDraft();
    std::vector<std::wstring> lines;
    ReadLines(SitePulse::ListFile(), lines);
    int row = 0;
    for (const std::wstring& line : lines)
    {
        size_t space = line.find(L' ');
        if (space == std::wstring::npos || space == 0 || line[0] == L'#' || row >= Rows) continue;
        text[row * 2] = line.substr(0, space);
        text[row * 2 + 1] = Trim(line.substr(space));
        row++;
    }
    caret = (int)text[0].size();
}

void SiteDraft::Focus(int to)
{
    field = (to + Fields) % Fields;
    caret = (int)text[field].size();
}

void SiteDraft::Type(const std::wstring& added)
{
    for (wchar_t c : added)
    {
        if (c < 32 || (c >= 127 && c < 160) || text[field].size() >= 200) continue;
        text[field].insert(text[field].begin() + caret++, c);
    }
    warning.clear();
}

bool SiteDraft::Press(WPARAM key, bool control, bool shift, HWND window)
{
    std::wstring& value = text[field];
    int length = (int)value.size();
    switch (key)
    {
    case VK_BACK:
        if (control) { value.clear(); caret = 0; } // clear the field
        else if (caret > 0) value.erase(--caret, 1);
        break;
    case VK_DELETE: if (caret < length) value.erase(caret, 1); break;
    case VK_LEFT: caret = std::max(0, caret - 1); break;
    case VK_RIGHT: caret = std::min(length, caret + 1); break;
    case VK_HOME: caret = 0; break;
    case VK_END: caret = length; break;
    case VK_TAB: Focus(field + (shift ? -1 : 1)); break;
    case VK_UP: Focus(field - 2); break;
    case VK_DOWN: Focus(field + 2); break;
    case 'V':
        if (!control) return false;
        Type(Trim(Clipboard(window)));
        break;
    default: return false;
    }
    return true;
}

bool SiteDraft::Save()
{
    std::vector<std::wstring> lines;
    for (int i = 0; i < Rows; i++)
    {
        std::wstring name = Trim(text[i * 2]), address = Trim(text[i * 2 + 1]);
        std::replace(name.begin(), name.end(), L' ', L'-');
        if (name.empty() && address.empty()) continue;
        if (!address.empty() && address.find(L"://") == std::wstring::npos) address = L"https://" + address;

        std::wstring host = Host(address);
        if (host.empty())
        {
            warning = L"Check address " + std::to_wstring(i + 1);
            Focus(i * 2 + 1);
            return false;
        }
        if (name.empty()) name = host.substr(0, host.find(L'.'));
        lines.push_back(name + L" " + address);
    }
    EnsureDataFolder();
    if (WriteLines(SitePulse::ListFile(), lines)) return true; // the island reloads it by itself
    warning = L"Could not save, try again";
    return false;
}
