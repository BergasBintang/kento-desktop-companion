// "Start with Windows": a sign-in task, because Windows holds back the registry Run entries for a while.
#pragma once

namespace Startup {
    bool Enabled();
    void Set(bool enabled);
    void Upgrade(); // moves an old Run entry over to the task
}
