// What is read from, and set in, Windows: the bar's readings and the power settings.
#pragma once
#include "common.h"

// Wi-Fi name, RAM, CPU and battery.
class SystemStats
{
public:
    std::vector<Segment> Read();

private:
    unsigned long long lastIdle = 0, lastTotal = 0;
    int cpu = 0;
    std::wstring network;
    int networkAge = 0;
    wchar_t networkIcon = 0;
    int signal = 0;             // Wi-Fi strength, 0-100

    int ReadCpu();
    void ReadNetwork();
    bool ReadWifi(std::wstring& name);
};

bool NetworkAvailable();

struct Power
{
    bool plugged;
    int percent;                // -1 when there is no battery
    int secondsLeft;            // -1 when unknown
};
Power ReadPowerStatus();

// The "when this happens, do that" settings of the current Windows power plan.
struct PowerRule
{
    static const int Choices = 4;
    const wchar_t* label;
    GUID group, setting;
    const wchar_t* names[Choices];
    DWORD values[Choices];      // what Windows stores for each choice

    long long Read(bool battery) const;             // -1 when it cannot be read
    bool Write(bool battery, DWORD value) const;
    // Names a time that is not one of the choices, such as one set in Windows itself.
    static std::wstring Describe(long long seconds);
};

const int PowerRuleCount = 4;
extern const PowerRule PowerRules[PowerRuleCount];
