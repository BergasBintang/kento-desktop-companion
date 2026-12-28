// Thin line icons with round ends, on a 24-unit grid, following the Lucide set
// (see THIRD-PARTY-NOTICES.txt).
#include "draw.h"
#include <cmath>

namespace {
    void Line(Graphics& g, Pen& pen, float x1, float y1, float x2, float y2)
    {
        g.DrawLine(&pen, x1, y1, x2, y2);
    }

    template <int N> void Lines(Graphics& g, Pen& pen, const PointF (&points)[N])
    {
        g.DrawLines(&pen, points, N);
    }

    void Rounded(Graphics& g, Pen& pen, float x, float y, float width, float height, float radius)
    {
        GraphicsPath path;
        Draw::RoundedPath(path, x, y, width, height, radius);
        g.DrawPath(&pen, &path);
    }

    // Signal as four rising lines. Weak Wi-Fi leaves the tall ones faint.
    void Signal(Graphics& g, Pen& pen, const Color& colour, int strength)
    {
        Pen faint(Fade(colour, colour.GetA() / 4), pen.GetWidth());
        faint.SetStartCap(LineCapRound);
        faint.SetEndCap(LineCapRound);
        for (int i = 0; i < 4; i++)
        {
            float x = 4 + i * 5.3f;
            Line(g, strength > i * 25 ? pen : faint, x, 20, x, 16 - i * 4.0f);
        }
    }

    // One side of the open battery outline: top, two rounded corners, bottom.
    void Side(Graphics& g, Pen& pen, float start, float edge, float end)
    {
        const float top = 6, bottom = 18, r = 2;
        float inward = start > edge ? 1.0f : -1.0f;
        GraphicsPath path;
        path.AddLine(start, top, edge + inward * r, top);
        path.AddBezier(edge + inward * r, top, edge, top, edge, top, edge, top + r);
        path.AddLine(edge, top + r, edge, bottom - r);
        path.AddBezier(edge, bottom - r, edge, bottom, edge, bottom, edge + inward * r, bottom);
        path.AddLine(edge + inward * r, bottom, end, bottom);
        g.DrawPath(&pen, &path);
    }

    void Battery(Graphics& g, Pen& pen, const Color& colour, const Segment& s)
    {
        Line(g, pen, 22, 10, 22, 14);
        if (s.detail == L"Plugged in")
        {
            // The outline opens up around the bolt.
            Side(g, pen, 7.9f, 2, 5.1f);
            Side(g, pen, 14.9f, 18, 15.1f);
            const PointF bolt[] = { {11, 7}, {8, 12}, {12, 12}, {9, 17} };
            Lines(g, pen, bolt);
        }
        else
        {
            Rounded(g, pen, 2, 6, 16, 12, 2);
            SolidBrush brush(colour);
            g.FillRectangle(&brush, 4.5f, 8.5f, 11 * s.level / 100.0f, 7.0f);
        }
    }
}

void Draw::Icon(Graphics& g, const Segment& s, float x, float middle, float scale, const Color& colour)
{
    GraphicsState state = g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(x, middle - IconSize / 2 * scale);
    g.ScaleTransform(scale * IconSize / 24, scale * IconSize / 24);

    Pen pen(colour, 1.6f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);

    switch (s.icon)
    {
    case L'\uE787': // calendar
        Rounded(g, pen, 3, 3, 18, 18, 2);
        Line(g, pen, 8, 2, 8, 5);
        Line(g, pen, 16, 2, 16, 5);
        Line(g, pen, 3, 9, 21, 9);
        break;
    case L'\uE823': // clock
    {
        g.DrawEllipse(&pen, 2, 2, 20, 20);
        const PointF hands[] = { {12, 6}, {12, 12}, {16, 14} };
        Lines(g, pen, hands);
        break;
    }
    case L'\uE701': // Wi-Fi
        Signal(g, pen, colour, _wtoi(s.detail.c_str()));
        break;
    case L'\uF384': // offline
        Signal(g, pen, colour, 0);
        Line(g, pen, 3, 3, 21, 21);
        break;
    case L'\uE774': // globe: wired connection, sites
        g.DrawEllipse(&pen, 2, 2, 20, 20);
        g.DrawEllipse(&pen, 8, 2, 8, 20);
        Line(g, pen, 2, 12, 22, 12);
        break;
    case L'\uEEA0': // memory stick
        Rounded(g, pen, 2, 6, 20, 10, 2);
        for (float at : { 8.0f, 12.0f, 16.0f }) Line(g, pen, at, 10, at, 12);
        for (float at : { 4.0f, 8.0f, 12.0f, 16.0f, 20.0f }) Line(g, pen, at, 16, at, 18);
        Line(g, pen, 2, 11, 3.5f, 11);
        Line(g, pen, 20.5f, 11, 22, 11);
        break;
    case L'\uE950': // processor
        Rounded(g, pen, 4, 4, 16, 16, 2);
        Rounded(g, pen, 8, 8, 8, 8, 1);
        for (float at : { 7.0f, 12.0f, 17.0f })
        {
            Line(g, pen, at, 2, at, 4);
            Line(g, pen, at, 20, at, 22);
            Line(g, pen, 2, at, 4, at);
            Line(g, pen, 20, at, 22, at);
        }
        break;
    case L'\uE716': // Claude Code: a little bot
    {
        Rounded(g, pen, 4, 8, 16, 12, 2);
        const PointF antenna[] = { {12, 8}, {12, 4}, {8, 4} };
        Lines(g, pen, antenna);
        Line(g, pen, 2, 14, 4, 14);
        Line(g, pen, 20, 14, 22, 14);
        Line(g, pen, 9, 13, 9, 15);
        Line(g, pen, 15, 13, 15, 15);
        break;
    }
    case L'\uE7B8': // drop shelf: a tray
    {
        const PointF outline[] = { {6, 4}, {18, 4}, {22, 12}, {22, 19}, {20, 20}, {4, 20}, {2, 19}, {2, 12} };
        g.DrawPolygon(&pen, outline, 8);
        const PointF lip[] = { {2, 12}, {8, 12}, {10, 15}, {14, 15}, {16, 12}, {22, 12} };
        Lines(g, pen, lip);
        break;
    }
    case L'\uE76E': // face picker: a smiley
        g.DrawEllipse(&pen, 2, 2, 20, 20);
        g.DrawArc(&pen, 7, 6, 10, 11, 35.0f, 110.0f);
        Line(g, pen, 9, 9, 9, 10);
        Line(g, pen, 15, 9, 15, 10);
        break;
    case L'\uE7F8': // power: a laptop
        Rounded(g, pen, 4, 5, 16, 11, 2);
        Line(g, pen, 2, 19, 22, 19);
        break;
    case L'\uE8D6': // music: two notes
        g.DrawEllipse(&pen, 3, 15, 6, 6);
        g.DrawEllipse(&pen, 15, 13, 6, 6);
        Line(g, pen, 9, 18, 9, 5);
        Line(g, pen, 21, 16, 21, 3);
        Line(g, pen, 9, 5, 21, 3);
        break;
    case L'\uEC00': // football: a ball
    {
        g.DrawEllipse(&pen, 2, 2, 20, 20);
        const PointF patch[] = { { 12, 8 }, { 16, 11 }, { 14.5f, 15.5f }, { 9.5f, 15.5f }, { 8, 11 } };
        g.DrawPolygon(&pen, patch, 5);
        Line(g, pen, 12, 8, 12, 2.5f);
        Line(g, pen, 16, 11, 21.5f, 9);
        Line(g, pen, 14.5f, 15.5f, 18, 20);
        Line(g, pen, 9.5f, 15.5f, 6, 20);
        Line(g, pen, 8, 11, 2.5f, 9);
        break;
    }
    case L'\uE895': // updates: an arrow down into a tray
        g.DrawLine(&pen, 12.0f, 3.0f, 12.0f, 14.0f);
        g.DrawLine(&pen, 7.0f, 9.5f, 12.0f, 14.5f);
        g.DrawLine(&pen, 17.0f, 9.5f, 12.0f, 14.5f);
        g.DrawLine(&pen, 4.0f, 20.0f, 20.0f, 20.0f);
        break;
    case L'\uE80A': // widgets: tiles
        Rounded(g, pen, 3, 3, 8, 8, 2);
        Rounded(g, pen, 13, 3, 8, 8, 2);
        Rounded(g, pen, 3, 13, 18, 8, 2);
        break;
    case L'\uE8A9': // tabs: two switches
        Rounded(g, pen, 3, 3, 18, 8, 4);
        g.DrawEllipse(&pen, 14.5f, 5.5f, 3.0f, 3.0f);
        Rounded(g, pen, 3, 13, 18, 8, 4);
        g.DrawEllipse(&pen, 6.5f, 15.5f, 3.0f, 3.0f);
        break;
    case L'\uE713': // settings: a gear
    {
        PointF teeth[32];
        for (int i = 0; i < 32; i++)
        {
            // Four points to a tooth: two out, two in.
            float angle = (i - 0.5f) * 0.19635f, radius = i % 4 < 2 ? 10.0f : 7.5f;
            teeth[i] = PointF(12 + radius * (float)cos(angle), 12 + radius * (float)sin(angle));
        }
        g.DrawPolygon(&pen, teeth, 32);
        g.DrawEllipse(&pen, 9, 9, 6, 6);
        break;
    }
    case L'\uE72B': // back
    {
        const PointF chevron[] = { { 15, 6 }, { 9, 12 }, { 15, 18 } };
        Lines(g, pen, chevron);
        break;
    }
    case L'\uE8B7': // folders
    {
        const PointF outline[] = { { 3, 19 }, { 3, 5 }, { 9, 5 }, { 11, 8 }, { 21, 8 }, { 21, 19 }, { 3, 19 } };
        Lines(g, pen, outline);
        break;
    }
    case L'\uEA8F': // alerts: a bell
        g.DrawArc(&pen, 6, 4, 12, 12, 180.0f, 180.0f);
        Line(g, pen, 6, 10, 6, 15);
        Line(g, pen, 18, 10, 18, 15);
        Line(g, pen, 6, 15, 4, 17);
        Line(g, pen, 18, 15, 20, 17);
        Line(g, pen, 4, 17, 20, 17);
        Line(g, pen, 10, 20, 14, 20);
        break;
    case L'\uE767': // speaker
    case L'\uE74F': // speaker, muted
    {
        const PointF cone[] = { {11, 5}, {6, 9}, {2, 9}, {2, 15}, {6, 15}, {11, 19} };
        g.DrawPolygon(&pen, cone, 6);
        if (s.icon == L'\uE767')
        {
            g.DrawArc(&pen, 9, 8, 8, 8, -50.0f, 100.0f);
            g.DrawArc(&pen, 5, 4, 16, 16, -50.0f, 100.0f);
        }
        else
        {
            Line(g, pen, 16, 9, 22, 15);
            Line(g, pen, 22, 9, 16, 15);
        }
        break;
    }
    case L'\uE720': // microphone
    case L'\uF781': // microphone, muted
        Rounded(g, pen, 9, 2, 6, 12, 3);
        g.DrawArc(&pen, 5, 5, 14, 14, 0.0f, 180.0f);
        Line(g, pen, 12, 19, 12, 22);
        if (s.icon == L'\uF781') Line(g, pen, 3, 3, 21, 21);
        break;
    case L'\uE765': // keyboard backlight
        Rounded(g, pen, 2, 6, 20, 13, 2);
        for (float at : { 6.0f, 10.0f, 14.0f, 18.0f }) Line(g, pen, at, 10, at, 10.01f);
        Line(g, pen, 7, 15, 17, 15);
        break;
    case L'\uE706': // brightness: a sun
        g.DrawEllipse(&pen, 8, 8, 8, 8);
        for (int i = 0; i < 8; i++)
        {
            float x = (float)cos(i * 0.785398), y = (float)sin(i * 0.785398);
            Line(g, pen, 12 + x * 7.5f, 12 + y * 7.5f, 12 + x * 10, 12 + y * 10);
        }
        break;
    default:
        Battery(g, pen, colour, s);
        break;
    }
    g.Restore(state);
}
