#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include "system.h"
#include <iphlpapi.h>
#include <wlanapi.h>

bool NetworkAvailable()
{
    ULONG size = 32 * 1024;
    std::vector<BYTE> buffer;
    ULONG result;
    do
    {
        buffer.resize(size);
        result = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                      nullptr, (IP_ADAPTER_ADDRESSES*)buffer.data(), &size);
    } while (result == ERROR_BUFFER_OVERFLOW);
    if (result != NO_ERROR) return false;

    for (auto* a = (IP_ADAPTER_ADDRESSES*)buffer.data(); a; a = a->Next)
        if (a->OperStatus == IfOperStatusUp && a->IfType != IF_TYPE_SOFTWARE_LOOPBACK && a->IfType != IF_TYPE_TUNNEL)
            return true;
    return false;
}

Power ReadPowerStatus()
{
    Power power = { false, -1, -1 };
    SYSTEM_POWER_STATUS status;
    if (!GetSystemPowerStatus(&status)) return power;
    power.plugged = status.ACLineStatus == 1;
    if (status.BatteryLifePercent <= 100) power.percent = status.BatteryLifePercent;
    if (status.BatteryLifeTime != (DWORD)-1) power.secondsLeft = (int)status.BatteryLifeTime;
    return power;
}

namespace {
    std::wstring BatteryDetail(const Power& power)
    {
        if (power.plugged) return L"Plugged in";
        if (power.secondsLeft < 0) return L"On battery";
        return std::to_wstring(power.secondsLeft / 3600) + L" h " + std::to_wstring(power.secondsLeft / 60 % 60) + L" min left";
    }

    unsigned long long Ticks(const FILETIME& time)
    {
        return ((unsigned long long)time.dwHighDateTime << 32) | time.dwLowDateTime;
    }
}

std::vector<Segment> SystemStats::Read()
{
    // The network changes rarely, so check it every 10 seconds only.
    if (networkAge == 0) ReadNetwork();
    networkAge = (networkAge + 1) % 10;

    std::vector<Segment> list;
    // Long network names are cut short so the bar never reaches the middle.
    std::wstring shown = network;
    if (shown.size() > 12)
    {
        shown = shown.substr(0, 11);
        shown.erase(shown.find_last_not_of(L' ') + 1);
        shown += L'\u2026';
    }
    list.push_back({ networkIcon, shown, -1, std::to_wstring(signal) });

    MEMORYSTATUSEX memory = { sizeof memory };
    if (GlobalMemoryStatusEx(&memory))
    {
        wchar_t detail[64];
        swprintf_s(detail, L"%.1f of %.1f GB", (memory.ullTotalPhys - memory.ullAvailPhys) / 1073741824.0,
                   memory.ullTotalPhys / 1073741824.0);
        list.push_back({ L'\uEEA0', std::to_wstring(memory.dwMemoryLoad) + L"%", (int)memory.dwMemoryLoad, detail });
    }

    int load = ReadCpu();
    list.push_back({ L'\uE950', std::to_wstring(load) + L"%", load, L"Processor" });

    Power power = ReadPowerStatus();
    if (power.percent >= 0)
        list.push_back({ L'\uE83F', std::to_wstring(power.percent) + L"%", power.percent, BatteryDetail(power) });
    return list;
}

int SystemStats::ReadCpu()
{
    FILETIME idleTime, kernelTime, userTime;
    if (!GetSystemTimes(&idleTime, &kernelTime, &userTime)) return cpu;
    unsigned long long idle = Ticks(idleTime);
    unsigned long long total = Ticks(kernelTime) + Ticks(userTime); // kernel time already includes idle time
    if (lastTotal != 0 && total > lastTotal)
        cpu = (int)(100.0 * (1.0 - (double)(idle - lastIdle) / (total - lastTotal)) + 0.5);
    lastIdle = idle;
    lastTotal = total;
    return cpu;
}

void SystemStats::ReadNetwork()
{
    if (!NetworkAvailable())
    {
        networkIcon = L'\uF384';
        network = L"Offline";
        return;
    }
    std::wstring wifi;
    bool onWifi = ReadWifi(wifi);
    networkIcon = onWifi ? L'\uE701' : L'\uE774';
    network = onWifi ? wifi : L"Online";
}

// False when not on Wi-Fi, or when Windows does not allow reading the name.
bool SystemStats::ReadWifi(std::wstring& name)
{
    HANDLE client = nullptr;
    DWORD version = 0;
    if (WlanOpenHandle(2, nullptr, &version, &client) != ERROR_SUCCESS) return false;

    bool found = false;
    PWLAN_INTERFACE_INFO_LIST list = nullptr;
    if (WlanEnumInterfaces(client, nullptr, &list) == ERROR_SUCCESS)
    {
        for (DWORD i = 0; i < list->dwNumberOfItems && !found; i++)
        {
            DWORD size = 0;
            WLAN_CONNECTION_ATTRIBUTES* connection = nullptr;
            if (WlanQueryInterface(client, &list->InterfaceInfo[i].InterfaceGuid, wlan_intf_opcode_current_connection,
                                   nullptr, &size, (PVOID*)&connection, nullptr) != ERROR_SUCCESS) continue;
            const DOT11_SSID& ssid = connection->wlanAssociationAttributes.dot11Ssid;
            if (ssid.uSSIDLength > 0)
            {
                name = Widen(std::string((const char*)ssid.ucSSID, std::min<ULONG>(ssid.uSSIDLength, 32)));
                signal = (int)connection->wlanAssociationAttributes.wlanSignalQuality;
                found = true;
            }
            WlanFreeMemory(connection);
        }
        WlanFreeMemory(list);
    }
    WlanCloseHandle(client, nullptr);
    return found;
}
