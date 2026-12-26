// What is being typed while the site list is edited inside the island.
#pragma once
#include "common.h"

class SiteDraft
{
public:
    static const int Rows = 4, Fields = Rows * 2;
    // Fields run left to right, top to bottom: name, address, name, address...
    std::wstring text[Fields];
    int field = 0, caret = 0;
    std::wstring warning;

    void Load();
    void Focus(int to);
    void Type(const std::wstring& added);
    // Editing and movement keys. False for keys it does not use.
    bool Press(WPARAM key, bool control, bool shift, HWND window);
    // Empty rows are dropped and a missing "https://" is added. False if something needs fixing.
    bool Save();
};
