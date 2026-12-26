#include "draw.h"
#include <cmath>

namespace {
    // Exponent 4 gives the familiar app-icon shape.
    float Ease(double value)
    {
        return (float)((value < 0 ? -1 : 1) * std::sqrt(std::fabs(value)));
    }

    void Pill(Graphics& g, float x, float y, float width, float height, const Color& colour)
    {
        GraphicsPath path;
        path.AddArc(x, y, height, height, 90, 180);
        path.AddArc(x + width - height, y, height, height, 270, 180);
        path.CloseFigure();
        SolidBrush brush(colour);
        g.FillPath(&brush, &path);
    }
}

// A squircle corner eases into the bend instead of starting it suddenly. This is one quarter
// of a superellipse around (cx, cy): from 'angle' onwards, a quarter turn clockwise.
void Draw::SquircleCorner(PointF (&points)[CornerPoints], float cx, float cy, float rx, float ry, int angle)
{
    for (int i = 0; i < CornerPoints; i++)
    {
        double turn = (angle + 90.0 * i / (CornerPoints - 1)) * 3.14159265358979 / 180;
        points[i] = PointF(cx + rx * Ease(std::cos(turn)), cy + ry * Ease(std::sin(turn)));
    }
}

void Draw::RoundedPath(GraphicsPath& path, float x, float y, float width, float height, float radius)
{
    float d = radius * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + width - d, y, d, d, 270, 90);
    path.AddArc(x + width - d, y + height - d, d, d, 0, 90);
    path.AddArc(x, y + height - d, d, d, 90, 90);
    path.CloseFigure();
}

// A squircle needs a little more room than a circle to look equally round, so the corner is stretched.
void Draw::SquirclePath(GraphicsPath& path, float x, float y, float width, float height, float radius)
{
    float r = std::min(radius * 1.5f, std::min(width, height) / 2);
    const float cx[] = { x + r, x + width - r, x + width - r, x + r };
    const float cy[] = { y + r, y + r, y + height - r, y + height - r };
    const int angle[] = { 180, 270, 0, 90 };
    PointF corner[CornerPoints];
    for (int i = 0; i < 4; i++)
    {
        SquircleCorner(corner, cx[i], cy[i], r, r, angle[i]);
        path.AddLines(corner, CornerPoints);
    }
    path.CloseFigure();
}

// A pill-shaped gauge: a faint track with the filled part on top.
void Draw::Gauge(Graphics& g, float x, float y, float width, float height, int level)
{
    SmoothingMode before = g.GetSmoothingMode();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Pill(g, x, y, width, height, Palette::Edge);
    if (level > 0)
        Pill(g, x, y, std::max(height, width * std::min(100, level) / 100.0f), height, Palette::Cream);
    g.SetSmoothingMode(before);
}
