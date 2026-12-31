// Shared by every part of Kento: Windows, GDI+, colours and small helpers.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <shellapi.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#include <string>
#include <vector>

using namespace Gdiplus;

namespace Palette {
    const Color Body(255, 11, 14, 34);       // the bar and the island
    const Color Edge(255, 52, 53, 66);       // the line under them
    const Color Cream(255, 240, 229, 207);   // text and icons
    const Color Good(255, 134, 214, 150);
    const Color Amber(255, 240, 190, 90);
    const Color Alarm(255, 235, 100, 100);
    const Color Grey(255, 128, 128, 128);
}

// The same colour at another opacity.
inline Color Fade(const Color& colour, int alpha)
{
    return Color((BYTE)std::max(0, std::min(255, alpha)), colour.GetR(), colour.GetG(), colour.GetB());
}

// One reading in the bar.
struct Segment
{
    wchar_t icon;
    std::wstring text;
    int level = -1;       // 0-100 draws a gauge, -1 draws none
    std::wstring detail;
};

// Files and text (util.cpp).
std::wstring Widen(const std::string& utf8);
std::string Narrow(const std::wstring& text);
std::wstring Trim(const std::wstring& text);
size_t WordStart(const std::wstring& text, size_t caret);     // where Ctrl+Backspace deletes back to
// How much bigger than 100% things are drawn on the screen holding this monitor or rectangle.
float ScaleAt(HMONITOR monitor);
float ScaleAt(const RECT& place);
std::wstring DataFolder();                                   // %LOCALAPPDATA%\Kento
void EnsureDataFolder();
bool Exists(const std::wstring& path);
unsigned long long LastWrite(const std::wstring& path);      // 0 when there is no file
bool ReadLines(const std::wstring& path, std::vector<std::wstring>& lines);
bool WriteLines(const std::wstring& path, const std::vector<std::wstring>& lines);
std::wstring ProgramPath();
