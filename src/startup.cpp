#include "common.h"
#include "startup.h"
#include <taskschd.h>
#include <lmcons.h>

namespace {
    const wchar_t* const RunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    const wchar_t* const AppName = L"Kento";

    bool HasRunEntry()
    {
        return RegGetValueW(HKEY_CURRENT_USER, RunKey, AppName, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    }

    void SetRunEntry(bool enabled)
    {
        HKEY key;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, RunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
        std::wstring command = L"\"" + ProgramPath() + L"\"";
        if (enabled)
            RegSetValueExW(key, AppName, 0, REG_SZ, (const BYTE*)command.c_str(), (DWORD)((command.size() + 1) * sizeof(wchar_t)));
        else
            RegDeleteValueW(key, AppName);
        RegCloseKey(key);
    }

    // The root folder of Task Scheduler, or null. Release it after use.
    ITaskFolder* Tasks()
    {
        ITaskService* service = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(TaskScheduler), nullptr, CLSCTX_INPROC_SERVER, __uuidof(ITaskService), (void**)&service)))
            return nullptr;
        ITaskFolder* folder = nullptr;
        VARIANT none = {};
        if (SUCCEEDED(service->Connect(none, none, none, none)))
        {
            BSTR root = SysAllocString(L"\\");
            service->GetFolder(root, &folder);
            SysFreeString(root);
        }
        service->Release();
        return folder;
    }

    std::wstring UserAccount()
    {
        wchar_t domain[256] = L"", name[UNLEN + 1] = L"";
        GetEnvironmentVariableW(L"USERDOMAIN", domain, 256);
        DWORD length = UNLEN + 1;
        GetUserNameW(name, &length);
        return std::wstring(domain) + L"\\" + name;
    }

    // One task for each Windows account that uses Kento.
    std::wstring TaskName(const wchar_t* app = AppName)
    {
        wchar_t name[UNLEN + 1] = L"";
        DWORD length = UNLEN + 1;
        GetUserNameW(name, &length);
        return std::wstring(app) + L" (" + name + L")";
    }

    std::wstring Escape(const std::wstring& text)
    {
        std::wstring result;
        for (wchar_t c : text)
        {
            if (c == L'&') result += L"&amp;";
            else if (c == L'<') result += L"&lt;";
            else if (c == L'>') result += L"&gt;";
            else result += c;
        }
        return result;
    }

    bool HasTask(const std::wstring& which = TaskName())
    {
        ITaskFolder* folder = Tasks();
        if (!folder) return false;
        BSTR name = SysAllocString(which.c_str());
        IRegisteredTask* task = nullptr;
        bool found = SUCCEEDED(folder->GetTask(name, &task));
        if (task) task->Release();
        SysFreeString(name);
        folder->Release();
        return found;
    }

    // Normal rights (an admin window would refuse dropped files), above the usual task priority,
    // and no stopping on battery or after three days.
    bool CreateTask()
    {
        std::wstring user = Escape(UserAccount());
        std::wstring xml =
            L"<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
            L"<Triggers><LogonTrigger><UserId>" + user + L"</UserId></LogonTrigger></Triggers>"
            L"<Principals><Principal><UserId>" + user + L"</UserId>"
            L"<LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>"
            L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>"
            L"<DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>"
            L"<StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
            L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>4</Priority></Settings>"
            L"<Actions><Exec><Command>" + Escape(ProgramPath()) + L"</Command></Exec></Actions></Task>";

        ITaskFolder* folder = Tasks();
        if (!folder) return false;
        BSTR name = SysAllocString(TaskName().c_str());
        BSTR text = SysAllocString(xml.c_str());
        VARIANT none = {};
        IRegisteredTask* task = nullptr;
        bool made = SUCCEEDED(folder->RegisterTask(name, text, TASK_CREATE_OR_UPDATE, none, none,
                                                   TASK_LOGON_INTERACTIVE_TOKEN, none, &task));
        if (task) task->Release();
        SysFreeString(text);
        SysFreeString(name);
        folder->Release();
        return made;
    }

    void DeleteTask(const std::wstring& which = TaskName())
    {
        ITaskFolder* folder = Tasks();
        if (!folder) return;
        BSTR name = SysAllocString(which.c_str());
        folder->DeleteTask(name, 0);
        SysFreeString(name);
        folder->Release();
    }
}

namespace Startup {
    bool Enabled() { return HasTask() || HasRunEntry(); }

    void Set(bool enabled)
    {
        if (!enabled)
        {
            DeleteTask();
            SetRunEntry(false);
        }
        else SetRunEntry(!CreateTask()); // the Run entry is the fallback if Windows refuses the task
    }

    // Run at every start: registers the task again, so it follows the program if its folder is
    // renamed, and replaces the one made under the old name (TopBar).
    void Upgrade()
    {
        std::wstring old = TaskName(L"TopBar");
        bool before = HasTask(old);
        if (before || Enabled()) Set(true);
        if (before && HasTask()) DeleteTask(old);
    }
}
