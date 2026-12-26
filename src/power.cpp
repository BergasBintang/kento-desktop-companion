#include "system.h"
#include <powrprof.h>

namespace {
    const GUID Buttons = { 0x4f971e89, 0xeebd, 0x4455, { 0xa8, 0xde, 0x9e, 0x59, 0x04, 0x0e, 0x73, 0x47 } };
    const GUID Display = { 0x7516b95f, 0xf776, 0x4464, { 0x8c, 0x53, 0x06, 0x16, 0x7f, 0x40, 0xcc, 0x99 } };
    const GUID Sleep_  = { 0x238c9fa8, 0x0aad, 0x41ed, { 0x83, 0xf4, 0x97, 0xbe, 0x24, 0x2c, 0x8f, 0x20 } };

    const GUID LidAction   = { 0x5ca83367, 0x6e45, 0x459f, { 0xa2, 0x7b, 0x47, 0x6b, 0x1d, 0x01, 0xc9, 0x36 } };
    const GUID PowerButton = { 0x7648efa3, 0xdd9c, 0x4e3e, { 0xb5, 0x66, 0x50, 0xf9, 0x29, 0x38, 0x62, 0x80 } };
    const GUID ScreenTimeout   = { 0x3c0bc021, 0xc8a8, 0x4e07, { 0xa9, 0x73, 0x6b, 0x14, 0xcb, 0xcb, 0x2b, 0x7e } };
    const GUID SleepAfter  = { 0x29f6c1db, 0x86da, 0x48c5, { 0x9f, 0xdb, 0xf2, 0xb6, 0x7b, 0x1f, 0x44, 0xda } };
}

// Times are stored in seconds; 0 means never.
const PowerRule PowerRules[PowerRuleCount] = {
    { L"Close lid", Buttons, LidAction, { L"Nothing", L"Sleep", L"Hibernate", L"Shut down" }, { 0, 1, 2, 3 } },
    { L"Power button", Buttons, PowerButton, { L"Nothing", L"Sleep", L"Hibernate", L"Shut down" }, { 0, 1, 2, 3 } },
    { L"Screen off", Display, ScreenTimeout, { L"5 min", L"15 min", L"1 hour", L"Never" }, { 300, 900, 3600, 0 } },
    { L"Sleep after", Sleep_, SleepAfter, { L"15 min", L"30 min", L"1 hour", L"Never" }, { 900, 1800, 3600, 0 } },
};

long long PowerRule::Read(bool battery) const
{
    GUID* scheme = nullptr;
    if (PowerGetActiveScheme(nullptr, &scheme) != ERROR_SUCCESS) return -1;
    DWORD value = 0;
    DWORD result = battery
        ? PowerReadDCValueIndex(nullptr, scheme, &group, &setting, &value)
        : PowerReadACValueIndex(nullptr, scheme, &group, &setting, &value);
    LocalFree(scheme);
    return result == ERROR_SUCCESS ? (long long)value : -1;
}

bool PowerRule::Write(bool battery, DWORD value) const
{
    GUID* scheme = nullptr;
    if (PowerGetActiveScheme(nullptr, &scheme) != ERROR_SUCCESS) return false;
    DWORD result = battery
        ? PowerWriteDCValueIndex(nullptr, scheme, &group, &setting, value)
        : PowerWriteACValueIndex(nullptr, scheme, &group, &setting, value);
    // Setting the plan active again makes Windows apply the change now.
    bool ok = result == ERROR_SUCCESS && PowerSetActiveScheme(nullptr, scheme) == ERROR_SUCCESS;
    LocalFree(scheme);
    return ok;
}

std::wstring PowerRule::Describe(long long seconds)
{
    if (seconds >= 3600 && seconds % 3600 == 0) return std::to_wstring(seconds / 3600) + L" h";
    return std::to_wstring(seconds / 60) + L" min";
}
