// One widget on the desktop, scrolled through like an iPhone stack (widgets.cpp).
// It exists only while at least one kind is chosen on the island's Widgets page.
#pragma once

namespace Widgets {
    const int Count = 4;
    extern const wchar_t* const Names[Count];   // note, speed, table, results

    void Start();                       // call once, after the fonts are loaded
    void Stop();                        // saves what is not saved yet
    bool Chosen(int kind);
    bool Blocked();                     // Windows arranges the icons itself, so no room can be made
    void Choose(int kind, bool on);
    int Offered();                      // how many of the kinds there are: two fewer without Football
    void Refresh();                     // after Football was switched on or off
}
