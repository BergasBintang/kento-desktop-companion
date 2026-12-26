// Kento folders: phone-style folders on the Desktop. What goes in really moves in.
// The idea and the way the Desktop is watched come from Prysm Folder by Peteboii (MIT);
// see THIRD-PARTY-NOTICES.txt.
//   folders.cpp       the folders themselves: files, icons, settings, Windows registration
//   folder_popup.cpp  the open folder
//   folder_mouse.cpp  clicks and drags on the Desktop
//   folder_drop.cpp   what can be dragged onto a folder
#pragma once
#include "common.h"

namespace Folders {
    void Start();                                  // once, on the main thread, after GDI+
    bool Forward(const std::wstring& file);        // hands a folder to the running Kento
    void NewFolder();                              // on the Desktop

    struct Look { bool animate = true; int grid = 2; bool rounded = true; };
    Look Settings();
    void Change(const Look& look);

    bool MenuRegistered();                         // right-click > New > Kento Folder
    void RegisterMenu();                           // asks Windows for permission if needed
}
