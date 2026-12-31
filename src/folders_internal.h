// Shared between the three folder files only.
#pragma once
#include "folders.h"
#include <shlobj.h>

namespace Folders {
    const UINT OpenMessage = WM_APP + 1, MouseMessage = WM_APP + 2, MoveMessage = WM_APP + 3;

    // What MoveMessage carries, to be moved once the drop has returned.
    struct Move
    {
        std::wstring directory;
        std::vector<std::wstring> paths;
        size_t before;                 // where among a folder's items they go; past the end for last
    };

    // folders.cpp
    std::wstring Desktop(bool shared);             // yours, or the one every account shares
    std::wstring IdOf(const std::wstring& file);   // empty when it has none yet
    std::wstring NameOf(const std::wstring& file); // as shown: no folder, no extension
    std::wstring Store(const std::wstring& id);    // where a folder's contents are kept
    std::vector<std::wstring> Items(const std::wstring& id);
    void Reorder(const std::wstring& id, const std::wstring& path, size_t before);
    // Puts what a folder has gained since it held 'previous' in front of item 'before' of those.
    void Insert(const std::wstring& id, const std::vector<std::wstring>& previous, size_t before);
    // Takes everything out to the Desktop and deletes the folder. All or nothing: when something cannot
    // be moved, 'stuck' names it and the folder is left as it was. 'restored' is false only if
    // something that had already left could not be put back.
    bool Delete(const std::wstring& file, HWND owner, std::wstring& stuck, bool& restored);
    void Rename(const std::wstring& id, const std::wstring& path, const std::wstring& name); // keeps its place
    bool Accepts(const std::vector<std::wstring>& paths);
    void MoveInto(const std::wstring& directory, const std::vector<std::wstring>& paths, HWND owner,
                  bool quiet = false);             // quiet: no messages from Windows, what cannot move stays
    Bitmap* Picture(const std::wstring& path, int size); // the caller deletes it; may be null
    void Scan();                                   // new folders, changed contents, deleted folders
    HWND Controller();

    // folder_popup.cpp. anchor is the folder's icon on screen.
    void Open(const std::wstring& file, const RECT& anchor, bool spring);
    void Close();
    bool IsOpen();
    bool IsOpen(const std::wstring& file);
    RECT PopupRect();
    bool PopupBusy();                              // a menu or a drag of its own is under way
    void Refresh();
    void DragEnded();

    // Accepts files dragged onto a window and hands them to a folder.
    IDropTarget* NewDropTarget(HWND window, bool popup);
    void SetOverlayFolder(const std::wstring& id);
    std::wstring OverlayFolder();
    void DropOnPopup(const std::vector<std::wstring>& paths, POINT at);
    bool PopupAccepts(const std::vector<std::wstring>& paths);
    void DragOverPopup(const std::vector<std::wstring>& paths, POINT at); // the icons make room
    void DragLeftPopup();

    // folder_mouse.cpp
    HWND DesktopList();                            // the window that draws the Desktop's icons
    IFolderView* DesktopView();                    // the caller releases it; may be null
    void WatchMouse(HWND controller);
    void Mouse(UINT message, POINT at);
    void DragTick();
    void InternalDrag(bool active);
    bool ItemRect(const std::wstring& file, RECT& rect);
}
