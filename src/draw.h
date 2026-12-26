// Everything that is drawn by hand: fonts, shapes, icons and faces.
#pragma once
#include "common.h"

namespace Draw {
    // Nunito, carried inside the program. Call once after GDI+ has started.
    void LoadFonts();
    const FontFamily* Family(bool bold);

    // Emoji and other characters Nunito lacks (richtext.cpp).
    bool NeedsRich(const std::wstring& text);
    bool Rich(Graphics& g, const std::wstring& text, float pixels, bool bold, const RectF& area,
              const Color& colour, StringAlignment align, bool wrap);

    // Shapes (shapes.cpp).
    const int CornerPoints = 25;
    void SquircleCorner(PointF (&points)[CornerPoints], float cx, float cy, float rx, float ry, int angle);
    void RoundedPath(GraphicsPath& path, float x, float y, float width, float height, float radius);
    void SquirclePath(GraphicsPath& path, float x, float y, float width, float height, float radius);
    void Gauge(Graphics& g, float x, float y, float width, float height, int level);

    // Icons (icons.cpp). Each fits a square IconSize wide, in 100%-scale units.
    const float IconSize = 16;
    void Icon(Graphics& g, const Segment& segment, float x, float middle, float scale, const Color& colour);
}

// The faces you can pick (faces.cpp). The eyes are drawn on top by the island.
enum class Face { Cat, Rounded, Eyes, Antenna, Visor };

namespace Faces {
    const int Count = 5;
    extern const wchar_t* const Names[Count];
    Face Current();
    void Choose(Face face);
    float EyeDrop(Face face);    // how far below the middle the eyes sit
    void Draw(Graphics& g, Face face, float x, float y, float scale, const Color& colour);
}
