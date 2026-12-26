// The island's outline, the face in the bar and what the eyes are saying.
#include "island.h"
#include "media.h"
#include "update.h"
#include <cmath>

// The eyes lean towards the pointer, blink, and change with the PC. Redraw only on change.
void Island::Watch()
{
    ULONGLONG now = GetTickCount64();
    Power power = ReadPowerStatus();
    if (power.plugged && !wasPlugged) happyUntil = now + 4000;
    wasPlugged = power.plugged;

    if (!IsWindowVisible(window)) return;

    Stroke(now);
    // A yawn now and then in the small hours.
    SYSTEMTIME time;
    GetLocalTime(&time);
    if (time.wHour < 5 && now >= nextYawn)
    {
        if (nextYawn) yawnUntil = now + 2000;
        nextYawn = now + 40000 + rand() % 40000;
    }

    Mood feeling = Feel(now, power);
    bool shut = now >= nextBlink;
    if (now >= nextBlink + 140)
    {
        shut = false;
        nextBlink = now + 2500 + rand() % 4000;
    }
    shut &= feeling == Mood::Calm || feeling == Mood::Busy || feeling == Mood::Worried;

    POINT next = {};
    if (feeling != Mood::Sleepy)
    {
        POINT pointer;
        GetCursorPos(&pointer);
        RECT place;
        GetWindowRect(window, &place);
        double dx = pointer.x - (place.left + (place.right - place.left) / 2);
        double dy = pointer.y - (place.top + barHeight * scale / 2);
        double distance = std::sqrt(dx * dx + dy * dy);
        if (distance >= 1)
        {
            double reach = std::min(1.0, distance / (300 * scale));
            next.x = std::lround(25 * reach * dx / distance);
            next.y = std::lround(20 * reach * dy / distance);
        }
    }

    bool quiet = audio.Microphone().muted;
    int lean = feeling == Mood::Vibing ? (now / 480 % 2 ? 1 : -1) : 0;
    if (next.x == look.x && next.y == look.y && shut == blinking && feeling == mood && quiet == shushed && lean == beat)
        return;
    beat = lean;
    shushed = quiet;
    look = next;
    blinking = shut;
    mood = feeling;
    Render();
}

// Stroking: the pointer going left and right over the face, four turns in quick succession.
void Island::Stroke(ULONGLONG now)
{
    POINT pointer;
    GetCursorPos(&pointer);
    RECT place;
    GetWindowRect(window, &place);
    bool on = std::abs(pointer.x - (place.left + place.right) / 2) <= 30 * scale &&
              pointer.y >= place.top && pointer.y <= place.top + barHeight * scale;
    if (!on || now - strokedAt > 700) strokes = strokeWay = 0;
    if (!on) return;
    int moved = pointer.x - strokeAt;
    if (std::abs(moved) < 4 * scale) return;
    int way = moved > 0 ? 1 : -1;
    if (way != strokeWay)
    {
        strokeWay = way;
        strokedAt = now;
        if (++strokes >= 5) loveUntil = now + 2500; // the first move is not a turn
    }
    strokeAt = pointer.x;
}

Island::Mood Island::Feel(ULONGLONG now, const Power& power) const
{
    if (now < loveUntil) return Mood::Love;                         // being stroked
    if (now < surprisedUntil) return Mood::Surprised;               // something is being dragged in
    if (now < happyUntil) return Mood::Happy;                       // charger in, Claude done, file kept
    int ram = 0, cpu = 0;
    bool offline = false;
    for (const Segment& s : segments)
    {
        if (s.icon == L'\uEEA0') ram = s.level;
        if (s.icon == L'\uE950') cpu = s.level;
        if (s.icon == L'\uF384') offline = true;
    }
    bool battery = !power.plugged && power.percent >= 0;
    if (unseen) return Mood::Alert;                                 // Claude needs you
    if (pulse.AnyDown()) return Mood::Worried;
    if (battery && power.percent <= 10) return Mood::Dizzy;         // nearly empty
    if (offline) return Mood::Sad;                                  // no internet
    if (ram >= 90 || (battery && power.percent <= 20)) return Mood::Worried;
    if (cpu >= 80) return Mood::Busy;
    Playing music = Media::Now();
    if (music.present && music.playing) return Mood::Vibing;

    if (now < yawnUntil) return Mood::Yawning;
    LASTINPUTINFO last = { sizeof last };
    bool idle = GetLastInputInfo(&last) && (GetTickCount() - last.dwTime) / 1000 >= 120;
    return idle ? Mood::Sleepy : Mood::Calm;                        // nobody at the PC
}

RectF Island::Shape() const
{
    float p = std::max(0.0f, progress);
    float width = (NotchWidth + (OpenWidth - NotchWidth) * p) * scale;
    float height = (barHeight + (tall - barHeight) * p) * scale;
    return RectF((Width() - width) / 2, 0, width, height);
}

// One line: the bar's bottom edge flows down around the island and back again.
void Island::DrawOutline(Graphics& g, const RectF& s)
{
    SolidBrush body(Palette::Body);
    float line = std::round(barHeight * scale) - 1; // the row of the bar's own line
    if (progress < 0.01f)
    {
        // Closed: stop 1px short, so the bar's own bottom line shows through, perfectly straight.
        g.SetSmoothingMode(SmoothingModeNone);
        g.FillRectangle(&body, s.X, 0.0f, s.Width, line);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        return;
    }

    float p = std::min(1.0f, std::max(0.0f, progress));
    float drop = s.GetBottom() - line;
    float wide = Shoulder * scale, round = (24 + 12 * p) * scale;
    float top = std::min(18 * scale, drop / 2);     // height of the curve leaving the bar
    float low = std::min(36 * scale, drop - top);   // height of the rounded bottom corner

    // Squircle corners, in order from the bar, down, across and back up.
    const int n = Draw::CornerPoints;
    PointF leaving[n], bottomLeft[n], bottomRight[n], joining[n];
    Draw::SquircleCorner(leaving, s.X - wide, line + top, wide, top, 270);
    Draw::SquircleCorner(bottomLeft, s.X + round, s.GetBottom() - low, round, low, 90);
    std::reverse(bottomLeft, bottomLeft + n);
    Draw::SquircleCorner(bottomRight, s.GetRight() - round, s.GetBottom() - low, round, low, 0);
    std::reverse(bottomRight, bottomRight + n);
    Draw::SquircleCorner(joining, s.GetRight() + wide, line + top, wide, top, 180);

    GraphicsPath edge;
    edge.AddLines(leaving, n);
    edge.AddLines(bottomLeft, n);
    edge.AddLines(bottomRight, n);
    edge.AddLines(joining, n);

    // Fill the shape closed along the top of the screen, then outline only its lower edge.
    GraphicsPath* filled = edge.Clone();
    filled->AddLine(joining[n - 1].X, joining[n - 1].Y, joining[n - 1].X, 0.0f);
    filled->AddLine(joining[n - 1].X, 0.0f, leaving[0].X, 0.0f);
    filled->CloseFigure();
    g.FillPath(&body, filled);
    delete filled;

    Pen pen(Palette::Edge, std::max(1.0f, std::round(scale * 0.67f)));
    g.DrawPath(&pen, &edge);
}

// The chosen face with two small strokes inside; only the eyes move.
void Island::DrawClosed(Graphics& g, const RectF& shape)
{
    float centre = shape.X + shape.Width / 2, middle = barHeight * scale / 2;
    Face face = Faces::Current();
    Faces::Draw(g, face, centre, middle, scale, Palette::Cream);
    // Beside the face while a new version waits, until it is installed or put off.
    Update::State update = Update::Now();
    if (update.phase == Update::Phase::Available && !update.later) Dot(g, centre + 30 * scale, middle - 9 * scale, Palette::Amber, 255);
    centre += look.x / 10.0f * scale;
    middle += (Faces::EyeDrop(face) + look.y / 10.0f) * scale;
    const Color& ink = face == Face::Visor ? Palette::Body : Palette::Cream; // dark on the solid visor
    bool mouthed = mood == Mood::Surprised || mood == Mood::Sad || mood == Mood::Yawning;
    centre += beat * 1.8f * scale;
    if (!shushed && mouthed)
    {
        middle -= 2.5f * scale;
        Mouth(g, centre, middle, ink);
    }
    if (shushed)
    {
        // Microphone off: the eyes move up to make room for a crossed-out mouth.
        middle -= 2.5f * scale;
        float y = middle + 8.5f * scale, r = 2.2f * scale;
        Pen mouth(ink, 1.6f * scale);
        mouth.SetStartCap(LineCapRound);
        mouth.SetEndCap(LineCapRound);
        g.DrawLine(&mouth, centre - r, y - r, centre + r, y + r);
        g.DrawLine(&mouth, centre + r, y - r, centre - r, y + r);
    }
    Eyes(g, centre, middle, ink);
}

// Under the eyes, for the moods that need one.
void Island::Mouth(Graphics& g, float centre, float middle, const Color& ink)
{
    float u = scale, y = middle + 8.5f * u;
    Pen pen(ink, 1.6f * u);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    if (mood == Mood::Sad) g.DrawArc(&pen, centre - 3.5f * u, y - u, 7 * u, 6 * u, 205.0f, 130.0f);
    else if (mood == Mood::Surprised) g.DrawEllipse(&pen, centre - 2 * u, y - 2 * u, 4 * u, 4 * u);
    else
    {
        SolidBrush open(ink);
        g.FillEllipse(&open, centre - 2.5f * u, y - 2.5f * u, 5 * u, 5.5f * u);
    }
}

void Island::Eyes(Graphics& g, float centre, float middle, const Color& ink)
{
    float u = scale;
    Pen pen(ink, 3 * u);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    for (int side : { -1, 1 })
    {
        float x = centre + side * 7 * u;
        if (mood == Mood::Love)           // two hearts
        {
            GraphicsPath heart;
            heart.AddBezier(x, middle + 3.5f * u, x - 6 * u, middle - 0.5f * u, x - 3.5f * u, middle - 5 * u, x, middle - 2 * u);
            heart.AddBezier(x, middle - 2 * u, x + 3.5f * u, middle - 5 * u, x + 6 * u, middle - 0.5f * u, x, middle + 3.5f * u);
            SolidBrush red(Palette::Alarm);
            g.FillPath(&red, &heart);
        }
        else if (mood == Mood::Surprised) // O O
        {
            pen.SetWidth(1.6f * u);
            g.DrawEllipse(&pen, x - 3 * u, middle - 3 * u, 6 * u, 6 * u);
        }
        else if (mood == Mood::Dizzy)     // x x
        {
            pen.SetWidth(1.8f * u);
            g.DrawLine(&pen, x - 2.8f * u, middle - 2.8f * u, x + 2.8f * u, middle + 2.8f * u);
            g.DrawLine(&pen, x + 2.8f * u, middle - 2.8f * u, x - 2.8f * u, middle + 2.8f * u);
        }
        else if (mood == Mood::Sad)       // drooping at the outer ends
        {
            pen.SetWidth(2.2f * u);
            g.DrawLine(&pen, x - side * 2.5f * u, middle - 1.5f * u, x + side * 2.5f * u, middle + 1.5f * u);
        }
        else if (mood == Mood::Happy || mood == Mood::Vibing) // ^ ^
        {
            pen.SetWidth(1.8f * u);
            g.DrawArc(&pen, x - 4 * u, middle - 2 * u, 8 * u, 8 * u, 200.0f, 140.0f);
        }
        else if (mood == Mood::Sleepy || mood == Mood::Yawning) // - -
        {
            pen.SetWidth(1.8f * u);
            g.DrawLine(&pen, x - 3 * u, middle + u, x + 3 * u, middle + u);
        }
        else if (blinking)
        {
            pen.SetWidth(2 * u);
            g.DrawLine(&pen, x - 2 * u, middle, x + 2 * u, middle);
        }
        else if (mood == Mood::Alert)     // wide awake: two round eyes
        {
            pen.SetWidth(5.5f * u);
            g.DrawLine(&pen, x, middle - 0.5f * u, x, middle + 0.5f * u);
        }
        else if (mood == Mood::Worried)   // inner ends tipped up: / and \ .
            g.DrawLine(&pen, x - side * 2.5f * u, middle - 3 * u, x + side * 2.5f * u, middle + 3 * u);
        else
        {
            float half = (mood == Mood::Busy ? 1 : 3.5f) * u;
            g.DrawLine(&pen, x, middle - half, x, middle + half);
        }
    }
}
