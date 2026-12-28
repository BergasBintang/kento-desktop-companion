// The open island: the row of tabs and what each one shows.
#include "island.h"
#include "widgets.h"
#include "update.h"
#include "claude_setup.h"
#include "football.h"
#include "tabs.h"
#include <cmath>
#include <shlwapi.h>

namespace {
    struct TabLook { const wchar_t* name; wchar_t icon; float nameWidth; };
    const TabLook TabLooks[] = {
        { L"Sites", L'\uE774', 40 }, { L"Claude", L'\uE716', 42 }, { L"Shelf", L'\uE7B8', 32 },
        { L"Music", L'\uE8D6', 38 },
        { L"Football", L'\uEC00', 46 },
        { L"Settings", L'\uE713', 48 },
        { L"Face", L'\uE76E', 34 }, { L"Power", L'\uE7F8', 42 },
        { L"Alerts", L'\uEA8F', 40 },
        { L"Folders", L'\uE8B7', 44 },
        { L"Widgets", L'\uE80A', 48 },
        { L"Updates", L'\uE895', 48 },
        { L"Tabs", L'\uE8A9', 28 },
    };
}

// ---- Where things are --------------------------------------------------------------------------

int Island::Width() const
{
    RECT place = {};
    GetWindowRect(window, &place);
    return place.right - place.left;
}

// Laid out against the fully open size, so text does not reflow while animating.
float Island::PanelLeft() const { return (Width() - OpenWidth * scale) / 2 + Pad * scale; }

Rect Island::Box(float x, float y, float width, float height) const
{
    return Rect((int)std::lround(PanelLeft() + x * scale), (int)std::lround(y * scale),
                (int)std::lround(width * scale), (int)std::lround(height * scale));
}

// On a settings page the gear carries that page's name, and leads back.
float Island::TabWidth(int i) const
{
    int look = i == Gear && (int)tab > Gear ? (int)tab : i;
    return 34 + TabLooks[look].nameWidth * reveal[i];
}

float Island::TabStart(int i) const
{
    float x = 0;
    for (int before : Tabs::Order())
    {
        if (before == i) break;
        if (Shown(before)) x += TabWidth(before) + 4;
    }
    return x;
}

float Island::StripRoom() const { return Inner - TabWidth(Gear) - 4; }

float Island::StripOverflow() const { return std::max(0.0f, TabStart(Gear) - 4 - StripRoom()); }

// The gear stays at the right end; the others scroll in the room left of it.
Rect Island::TabButton(int i) const
{
    float x = i == Gear ? Inner - TabWidth(Gear) : dragging && i == held ? heldAt : TabStart(i) - stripScroll + slide[i];
    return Box(x, 44, TabWidth(i), 26);
}

int Island::TabAt(POINT at) const
{
    if (TabButton(Gear).Contains(at.x, at.y)) return Gear;
    if (!Box(0, 44, StripRoom(), 26).Contains(at.x, at.y)) return -1; // scrolled out of sight
    for (int i = 0; i < Gear; i++)
        if (Shown(i) && TabButton(i).Contains(at.x, at.y)) return i;
    return -1;
}

Rect Island::PageSlot(int i) const
{
    const float gap = 8;
    float width = (Inner - gap * (PagesPerRow - 1)) / PagesPerRow;
    return Box(i % PagesPerRow * (width + gap), 84.0f + i / PagesPerRow * 78, width, 70);
}

Rect Island::EditButton() const { return Box(Inner - 44, 172, 44, 20); }

Rect Island::FieldBox(int i) const
{
    bool name = i % 2 == 0;
    return Box(name ? 0.0f : 96.0f, 80.0f + i / 2 * 31, name ? 90.0f : Inner - 96, 26);
}

Rect Island::DraftButton(bool save) const { return Box(Inner - (save ? 70.0f : 144.0f), 208, 70, 26); }

Rect Island::ShelfSlot(int i) const { return Box(i * 78.0f, 92, 74, 70); }

Rect Island::CloseButton(int i) const
{
    Rect slot = ShelfSlot(i);
    int size = (int)(16 * scale);
    return Rect(slot.GetRight() - size, slot.Y, size, size);
}

Rect Island::FaceSlot(int i) const
{
    float width = Inner / Faces::Count;
    return Box(i * width, 88, width - 4, 74);
}

// The battery / plugged-in switch.
Rect Island::SourceButton(bool battery) const { return Box(battery ? 0 : Inner / 2, 78, Inner / 2 - 4, 24); }

Rect Island::PowerButton(int row, int choice) const
{
    float width = (Inner - 72) / PowerRule::Choices;
    return Box(72 + choice * width, 110.0f + row * 30, width - 2, 24);
}

Rect Island::MessageButton(int row) const { return Box(Inner - 146, 122.0f + row * 24, 46, 20); }

Rect Island::SecondsButton() const { return Box(Inner - 64, 78, 64, 22); }

Rect Island::AlertButton(int row, bool popup) const { return Box(Inner - (popup ? 46.0f : 96.0f), 122.0f + row * 24, 46, 20); }

Rect Island::FolderChoice(int row, bool second) const { return Box(Inner - (second ? 66.0f : 138.0f), 80.0f + row * 28, 66, 22); }
Rect Island::FolderButton(bool menu) const { return Box(menu ? 110.0f : 0.0f, 168, menu ? Inner - 110 : 100, 24); }

// ---- Drawing -----------------------------------------------------------------------------------

void Island::Text(Graphics& g, const std::wstring& text, float size, bool bold, const RectF& area, int alpha,
                  StringAlignment align, const Color& colour)
{
    bool wrap = size >= 14 || text.find(L'\n') != std::wstring::npos;
    if (Draw::NeedsRich(text) && Draw::Rich(g, text, size * scale, bold, area, Fade(colour, alpha), align, wrap)) return;
    Font font(Draw::Family(bold), size * scale, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(Fade(colour, alpha));
    StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    if (!wrap) format.SetFormatFlags(StringFormatFlagsNoWrap);
    g.DrawString(text.c_str(), -1, &font, area, &format, &brush);
}

namespace {
    RectF AsFloat(const Rect& r) { return RectF((float)r.X, (float)r.Y, (float)r.Width, (float)r.Height); }
}

// A rounded box. The radius is in 100%-scale units.
void Island::Fill(Graphics& g, const Rect& box, float radius, const Color& colour)
{
    GraphicsPath path;
    Draw::RoundedPath(path, (float)box.X, (float)box.Y, (float)box.Width, (float)box.Height, radius * scale);
    SolidBrush brush(colour);
    g.FillPath(&brush, &path);
}

void Island::Dot(Graphics& g, float x, float y, const Color& colour, int alpha)
{
    SolidBrush brush(Fade(colour, alpha));
    g.FillEllipse(&brush, x - 3.5f * scale, y - 3.5f * scale, 7 * scale, 7 * scale);
}

void Island::DrawOpen(Graphics& g, const RectF& shape, int alpha)
{
    g.SetClip(shape);
    if (levelUntil != 0) DrawLevel(g, alpha); // also while it closes
    else if (hasNotice) DrawNotice(g, alpha);
    else
    {
        DrawTabs(g, alpha);
        if (editing) DrawEditor(g, alpha);
        else switch (tab)
        {
        case Tab::Sites: DrawSites(g, alpha); break;
        case Tab::Claude: DrawSessions(g, alpha); break;
        case Tab::Shelf: DrawShelf(g, alpha); break;
        case Tab::Music: DrawMusic(g, alpha); break;
        case Tab::Football: DrawFootball(g, alpha); break;
        case Tab::Settings: DrawSettings(g, alpha); break;
        case Tab::Face: DrawFaces(g, alpha); break;
        case Tab::Power: DrawPower(g, alpha); break;
        case Tab::Alerts: DrawAlerts(g, alpha); break;
        case Tab::Folders: DrawFolders(g, alpha); break;
        case Tab::Widgets: DrawWidgets(g, alpha); break;
        case Tab::Updates: DrawUpdates(g, alpha); break;
        case Tab::Tabs: DrawTabChoices(g, alpha); break;
        }
    }
    g.ResetClip();
}

void Island::DrawNotice(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u;
    const Color dot = notice.kind == L"down" ? Palette::Alarm : notice.kind == L"waiting" || notice.kind == L"update" ? Palette::Amber : Palette::Good;
    Dot(g, left + 6 * u, 62 * u, dot, alpha);
    Text(g, notice.title, 15, true, RectF(left + 22 * u, 40 * u, width - 22 * u, 22 * u), alpha, StringAlignmentNear);
    Text(g, notice.message, 12, false, RectF(left + 22 * u, 62 * u, width - 22 * u, 22 * u),
         (int)(alpha * 0.7f), StringAlignmentNear);
}

void Island::DrawTabs(Graphics& g, int alpha)
{
    GraphicsState saved = g.Save();
    g.SetClip(Box(0, 44, StripRoom(), 26), CombineModeIntersect);
    for (int i = 0; i < Gear; i++)
        if (Shown(i) && !(dragging && i == held)) DrawTab(g, i, alpha);
    if (dragging) DrawTab(g, held, alpha); // over the others
    g.Restore(saved);
    DrawTab(g, Gear, alpha);
}

void Island::DrawTab(Graphics& g, int i, int alpha)
{
    float u = scale;
    bool page = i == Gear && (int)tab > Gear;
    const TabLook& look = TabLooks[page ? (int)tab : i];
    Rect button = TabButton(i);
    float open = reveal[i];
    bool chosen = i == (int)tab || page;
    float back = chosen ? open : i == pointed ? open * 0.5f : 0;
    if (dragging && i == held)
    {
        Fill(g, button, 12, Fade(Palette::Body, alpha));
        back = 1.8f;
    }
    Fill(g, button, 12, Fade(Palette::Cream, (int)(alpha / 8 * back)));
    int shade = (int)(alpha * (0.55f + 0.45f * open));
    Draw::Icon(g, Segment{ page ? L'\uE72B' : look.icon }, button.X + 9 * u, button.Y + button.Height / 2.0f, u,
               Fade(Palette::Cream, shade));
    if (open > 0)
    {
        // The name is uncovered as the tab widens.
        GraphicsState saved = g.Save();
        g.SetClip(button, CombineModeIntersect);
        Text(g, look.name, 11, true,
             RectF(button.X + 28 * u, (float)button.Y, (look.nameWidth + 6) * u, (float)button.Height),
             (int)(shade * open), StringAlignmentNear);
        g.Restore(saved);
    }

    // A small dot on a tab that wants attention.
    bool waiting = false;
    for (const ClaudeSession& s : sessions) waiting |= s.state == L"waiting";
    bool sites = i == (int)Tab::Sites && pulse.AnyDown(), claude = i == (int)Tab::Claude && waiting;
    Update::State update = Update::Now();
    bool offered = i == Gear && !page && update.phase == Update::Phase::Available && !update.later;
    if (sites || claude || offered)
        Dot(g, button.GetRight() - 7 * u, button.Y + 7 * u, sites ? Palette::Alarm : Palette::Amber, alpha);
}

// The gear page: one tile for each settings page.
void Island::DrawSettings(Graphics& g, int alpha)
{
    float u = scale;
    for (int i = 0; i < PageCount; i++)
    {
        const TabLook& look = TabLooks[Gear + 1 + i];
        Rect slot = PageSlot(i);
        GraphicsPath path;
        Draw::SquirclePath(path, (float)slot.X, (float)slot.Y, (float)slot.Width, (float)slot.Height, 14 * u);
        SolidBrush brush(Fade(Palette::Cream, alpha / 14));
        g.FillPath(&brush, &path);
        Draw::Icon(g, Segment{ look.icon }, slot.X + slot.Width / 2.0f - 9 * u, slot.Y + 26 * u, u * 1.2f,
                   Fade(Palette::Cream, alpha));
        Text(g, look.name, 11, false, RectF((float)slot.X, slot.Y + 44 * u, (float)slot.Width, 18 * u),
             (int)(alpha * 0.8f), StringAlignmentCenter);
    }
}

void Island::DrawSites(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u;
    std::vector<Site> sites = pulse.Sites();
    for (size_t i = 0; i < sites.size(); i++)
    {
        const Site& site = sites[i];
        float y = (80 + i * 20.0f) * u;
        Dot(g, left + 4 * u, y + 10 * u, site.up < 0 ? Palette::Grey : site.up ? Palette::Good : Palette::Alarm, alpha);
        Text(g, site.name, 12, false, RectF(left + 14 * u, y, 180 * u, 20 * u), alpha, StringAlignmentNear);
        Text(g, site.up < 0 ? L"checking" : site.up ? L"online" : L"down", 11, false,
             RectF(left + 200 * u, y, width - 200 * u, 20 * u), (int)(alpha * 0.6f), StringAlignmentFar);
    }
    if (sites.empty())
        Text(g, L"Add the sites to keep an eye on", 12, false, RectF(left, 102 * u, width, 40 * u), (int)(alpha * 0.5f),
             StringAlignmentCenter);
    Text(g, L"Edit list", 11, true, AsFloat(EditButton()), (int)(alpha * 0.8f), StringAlignmentFar);
}

void Island::DrawEditor(Graphics& g, int alpha)
{
    float u = scale;
    for (int i = 0; i < SiteDraft::Fields; i++)
    {
        Rect box = FieldBox(i);
        bool active = i == draft.field;
        Fill(g, box, 9, Fade(Palette::Cream, alpha / (active ? 7 : 11)));
        if (active)
        {
            GraphicsPath path;
            Draw::RoundedPath(path, (float)box.X, (float)box.Y, (float)box.Width, (float)box.Height, 9 * u);
            Pen pen(Fade(Palette::Cream, alpha / 2), u);
            g.DrawPath(&pen, &path);
        }
        DrawInput(g, i, box, alpha);
    }
    Text(g, draft.warning, 11, false, RectF(PanelLeft(), 208 * u, 180 * u, 26 * u), alpha, StringAlignmentNear,
         Palette::Alarm);

    Rect cancel = DraftButton(false), save = DraftButton(true);
    Fill(g, save, 12, Fade(Palette::Cream, alpha));
    Text(g, L"Cancel", 11, true, AsFloat(cancel), (int)(alpha * 0.7f), StringAlignmentCenter);
    Text(g, L"Save", 11, true, AsFloat(save), alpha, StringAlignmentCenter, Palette::Body);
}

// One line of typed text, scrolled so the cursor stays in view.
void Island::DrawInput(Graphics& g, int index, const Rect& box, int alpha)
{
    const std::wstring& value = draft.text[index];
    bool active = index == draft.field;
    float pad = 8 * scale, room = box.Width - 2 * pad;

    Font font(Draw::Family(false), 11.5f * scale, FontStyleRegular, UnitPixel);
    StringFormat format(StringFormat::GenericTypographic());
    format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsMeasureTrailingSpaces);
    format.SetLineAlignment(StringAlignmentCenter);

    float caret = 0;
    if (active && draft.caret > 0)
    {
        RectF measured;
        g.MeasureString(value.c_str(), draft.caret, &font, RectF(0, 0, 4000, (float)box.Height), &format, &measured);
        caret = measured.Width;
    }
    float scroll = std::max(0.0f, caret - room);

    GraphicsState saved = g.Save();
    g.SetClip(RectF(box.X + pad, (float)box.Y, room + 2 * scale, (float)box.Height), CombineModeIntersect);
    SolidBrush brush(Fade(Palette::Cream, value.empty() ? alpha / 3 : alpha));
    std::wstring shown = value.empty() && !active ? (index % 2 == 0 ? L"name" : L"address") : value;
    g.DrawString(shown.c_str(), -1, &font, RectF(box.X + pad - scroll, (float)box.Y, 4000, (float)box.Height),
                 &format, &brush);
    if (active)
    {
        Pen pen(Fade(Palette::Cream, alpha), scale);
        float x = box.X + pad + caret - scroll;
        g.DrawLine(&pen, x, box.Y + 6 * scale, x, box.GetBottom() - 6 * scale);
    }
    g.Restore(saved);
}

int Island::SessionsShown() const { return std::min((int)sessions.size(), SessionRows); }
float Island::SessionsFoot() const { return 84.0f + std::max(3, SessionsShown()) * 26; }

// Recent versions need no connection at all. It is there for the older ones.
std::wstring Island::ConnectLink() const
{
    switch (ClaudeSetup::Now())
    {
    case ClaudeSetup::State::On: return L"Disconnect";
    case ClaudeSetup::State::Moved: return L"Connect again";
    case ClaudeSetup::State::Off: return sessions.empty() ? L"Connect" : L"";
    default: return L"";
    }
}

void Island::ClickSessions(POINT at)
{
    std::wstring link = ConnectLink();
    if (link.empty() || !Box(Inner - 84, SessionsFoot(), 84, 16).Contains(at.x, at.y)) return;
    bool ok = link == L"Disconnect" ? ClaudeSetup::Disconnect() : ClaudeSetup::Connect();
    claudeWarning = ok ? L"" : L"Could not change the settings";
    Render();
}

void Island::ScrollSessions(int wheel)
{
    sessionWheel += wheel;
    int rows = sessionWheel / WHEEL_DELTA;
    if (rows == 0) return;
    sessionWheel -= rows * WHEEL_DELTA;
    sessionTop = std::max(0, std::min((int)sessions.size() - SessionRows, sessionTop - rows));
    Render();
}

// Every Claude Code running on this PC, the ones that need you first.
void Island::DrawSessions(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u;
    int count = (int)sessions.size(), top = std::max(0, std::min(count - SessionRows, sessionTop));
    if (count == 0)
        Text(g, L"No Claude Code session is running", 12, false, RectF(left, 100 * u, width, 30 * u), (int)(alpha * 0.5f),
             StringAlignmentCenter);
    for (int row = 0; row < SessionsShown(); row++)
    {
        const ClaudeSession& s = sessions[top + row];
        float y = (82 + row * 26.0f) * u;
        Dot(g, left + 4 * u, y + 11 * u, s.state == L"waiting" ? Palette::Amber : s.state == L"finished" ? Palette::Good
            : s.state == L"working" ? Palette::Cream : Palette::Grey, alpha);
        Text(g, s.project, 12, false, RectF(left + 14 * u, y, 180 * u, 22 * u), alpha, StringAlignmentNear);
        unsigned long long now = ClaudeWatch::Clock(), minutes = s.since > 0 && now > s.since ? (now - s.since) / 60000 : 0;
        std::wstring state = s.state == L"waiting" ? L"needs you" : s.state;
        if (minutes >= 60) state += L" \u00B7 " + std::to_wstring(minutes / 60) + L" h";
        else if (minutes >= 1) state += L" \u00B7 " + std::to_wstring(minutes) + L" min";
        Text(g, state, 11, false, RectF(left + 196 * u, y, width - 196 * u, 22 * u), (int)(alpha * 0.6f),
             StringAlignmentFar);
    }
    if (count > SessionRows)
    {
        float track = SessionRows * 26.0f - 4, thumb = std::max(16.0f, track * SessionRows / count);
        Fill(g, Box(Inner + 6, 82, 3, track), 1.5f, Fade(Palette::Cream, alpha / 12));
        Fill(g, Box(Inner + 6, 82 + (track - thumb) * top / (count - SessionRows), 3, thumb), 1.5f, Fade(Palette::Cream, alpha / 2));
    }

    std::wstring link = ConnectLink();
    ClaudeSetup::State setup = ClaudeSetup::Now();
    const wchar_t* why = link == L"Connect" ? L"Older Claude Code version? Connect it once" : setup == ClaudeSetup::State::Moved ? L"Kento has moved since it was connected"
                       : count > SessionRows ? L"Scroll for more" : L"";
    Text(g, claudeWarning.empty() ? why : claudeWarning.c_str(), 9.5f, false, AsFloat(Box(0, SessionsFoot(), Inner - 88, 16)),
         claudeWarning.empty() ? (int)(alpha * 0.5f) : alpha, StringAlignmentNear, claudeWarning.empty() ? Palette::Cream : Palette::Alarm);
    Text(g, link, 10, link != L"Disconnect", AsFloat(Box(Inner - 84, SessionsFoot(), 84, 16)),
         (int)(alpha * (link == L"Disconnect" ? 0.5f : 0.9f)), StringAlignmentFar);
}

void Island::DrawShelf(Graphics& g, int alpha)
{
    float u = scale;
    if (shelf.items.empty())
    {
        RectF area(PanelLeft(), 92 * u, Inner * u, 70 * u);
        GraphicsPath path;
        Draw::SquirclePath(path, area.X, area.Y, area.Width, area.Height, 16 * u);
        Pen pen(Fade(Palette::Cream, alpha / 4), u);
        pen.SetDashStyle(DashStyleDash);
        g.DrawPath(&pen, &path);
        Text(g, L"Drop files here", 12, false, area, (int)(alpha * 0.5f), StringAlignmentCenter);
    }
    for (int i = 0; i < (int)shelf.items.size(); i++)
    {
        Rect slot = ShelfSlot(i);
        GraphicsPath path;
        Draw::SquirclePath(path, (float)slot.X, (float)slot.Y, (float)slot.Width, (float)slot.Height, 14 * u);
        SolidBrush brush(Fade(Palette::Cream, alpha / 8));
        g.FillPath(&brush, &path);
        Text(g, PathFindFileNameW(shelf.items[i].c_str()), 10, false,
             RectF(slot.X + 4 * u, slot.Y + 24 * u, slot.Width - 8 * u, 30 * u), alpha, StringAlignmentCenter);
        Text(g, L"\u00D7", 13, false, AsFloat(CloseButton(i)), (int)(alpha * 0.7f), StringAlignmentCenter);
    }
}

// One tile for each face; the chosen one is lit.
void Island::DrawFaces(Graphics& g, int alpha)
{
    float u = scale;
    for (int i = 0; i < Faces::Count; i++)
    {
        Rect slot = FaceSlot(i);
        bool chosen = (int)Faces::Current() == i;
        GraphicsPath path;
        Draw::SquirclePath(path, (float)slot.X, (float)slot.Y, (float)slot.Width, (float)slot.Height, 14 * u);
        SolidBrush brush(Fade(Palette::Cream, alpha / (chosen ? 7 : 20)));
        g.FillPath(&brush, &path);

        Face face = (Face)i;
        float x = slot.X + slot.Width / 2.0f, y = slot.Y + 30 * u;
        Faces::Draw(g, face, x, y, u, Fade(Palette::Cream, alpha));
        Pen pen(Fade(face == Face::Visor ? Palette::Body : Palette::Cream, alpha), 3 * u);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        float eye = y + Faces::EyeDrop(face) * u;
        g.DrawLine(&pen, x - 7 * u, eye - 3.5f * u, x - 7 * u, eye + 3.5f * u);
        g.DrawLine(&pen, x + 7 * u, eye - 3.5f * u, x + 7 * u, eye + 3.5f * u);
        Text(g, Faces::Names[i], 10, false, RectF((float)slot.X, slot.Y + 52 * u, (float)slot.Width, 18 * u),
             (int)(alpha * (chosen ? 1 : 0.55f)), StringAlignmentCenter);
    }
}

// Pick battery or charger, then one choice per rule. The current one is filled in.
void Island::DrawPower(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u;
    auto pill = [&](const Rect& button, const wchar_t* text, bool chosen) {
        Fill(g, button, 11, Fade(Palette::Cream, chosen ? alpha : alpha / 14));
        Text(g, text, 9.5f, true, AsFloat(button), (int)(alpha * (chosen ? 1 : 0.7f)), StringAlignmentCenter,
             chosen ? Palette::Body : Palette::Cream);
    };

    pill(SourceButton(true), L"On battery", onBattery);
    pill(SourceButton(false), L"Plugged in", !onBattery);
    for (int row = 0; row < PowerRuleCount; row++)
    {
        const PowerRule& rule = PowerRules[row];
        // A time set elsewhere to something not offered here is shown next to the label.
        std::wstring label = rule.label;
        bool offered = false;
        for (DWORD value : rule.values) offered |= rules[row] == value;
        if (row >= 2 && rules[row] > 0 && !offered)
            label = (row == 2 ? L"Screen " : L"Sleep ") + PowerRule::Describe(rules[row]);
        Text(g, label, 10.5f, false, RectF(left, (110 + row * 30.0f) * u, 72 * u, 24 * u), (int)(alpha * 0.65f),
             StringAlignmentNear);
        for (int i = 0; i < PowerRule::Choices; i++)
            pill(PowerButton(row, i), rule.names[i], rules[row] == rule.values[i]);
    }
    Text(g, powerWarning, 11, false, RectF(left, 224 * u, width, 14 * u), alpha, StringAlignmentCenter, Palette::Alarm);
}

// How alerts look, then one line per app: on the island, and as a Windows popup.
void Island::DrawAlerts(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u;
    auto pill = [&](const Rect& button, const std::wstring& text, bool chosen) {
        Fill(g, button, 10, Fade(Palette::Cream, chosen ? alpha : alpha / 14));
        Text(g, text, 9.5f, true, AsFloat(button), (int)(alpha * (chosen ? 1 : 0.7f)), StringAlignmentCenter,
             chosen ? Palette::Body : Palette::Cream);
    };

    Text(g, L"Each alert stays for", 11, false, RectF(left, 78 * u, width - 70 * u, 22 * u), (int)(alpha * 0.65f),
         StringAlignmentNear);
    pill(SecondsButton(), std::to_wstring(alerts.Seconds()) + L" sec", false);

    Text(g, L"Shows", 9.5f, true, AsFloat(Box(Inner - 146, 103, 46, 18)), (int)(alpha * 0.55f), StringAlignmentCenter);
    Text(g, L"Island", 9.5f, true, AsFloat(Box(Inner - 96, 103, 46, 18)), (int)(alpha * 0.55f), StringAlignmentCenter);
    Text(g, L"Popup", 9.5f, true, AsFloat(Box(Inner - 46, 103, 46, 18)), (int)(alpha * 0.55f), StringAlignmentCenter);

    std::vector<int> lines = AlertLines();
    int count = (int)lines.size();
    for (int row = 0; row < AlertRows && alertTop + row < count; row++)
    {
        int line = lines[alertTop + row];
        if (line < 0)
        {
            const std::wstring& name = alerts.Sources()[-1 - line].name;
            wchar_t letter = name.empty() || !iswalpha(name[0]) ? L'#' : (wchar_t)towupper(name[0]);
            float y = 122 + row * 24.0f;
            Text(g, std::wstring(1, letter), 10.5f, true, AsFloat(Box(0, y, 14, 20)), (int)(alpha * 0.9f),
                 StringAlignmentNear, Palette::Amber);
            SolidBrush rule(Fade(Palette::Cream, alpha / 6));
            g.FillRectangle(&rule, Box(18, y + 10, Inner - 18, 1));
            continue;
        }
        size_t index = line;
        const AlertSource& source = alerts.Sources()[index];
        Text(g, source.name, 11.5f, false, RectF(left, (122 + row * 24.0f) * u, width - 152 * u, 20 * u), alpha,
             StringAlignmentNear);
        bool popup = alerts.Popup(index);
        pill(MessageButton(row), source.message ? L"Full" : L"Title", false);
        pill(AlertButton(row, false), source.island ? L"On" : L"Off", source.island);
        pill(AlertButton(row, true), popup ? L"On" : L"Off", popup);
    }

    // A thin bar beside the list: how far down it you are.
    if (count > AlertRows)
    {
        float track = AlertRows * 24.0f - 4, thumb = std::max(16.0f, track * AlertRows / count);
        float y = 122 + (track - thumb) * alertTop / (count - AlertRows);
        Fill(g, Box(Inner + 6, 122, 3, track), 1.5f, Fade(Palette::Cream, alpha / 12));
        Fill(g, Box(Inner + 6, y, 3, thumb), 1.5f, Fade(Palette::Cream, alpha / 2));
    }
    Text(g, alertNote, 9.5f, false, AsFloat(Box(0, 103, Inner - 148, 18)), (int)(alpha * 0.8f), StringAlignmentNear,
         Palette::Amber);
}

// How Kento folders look, and making new ones.
void Island::DrawFolders(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft();
    auto pill = [&](const Rect& button, const std::wstring& text, bool chosen) {
        Fill(g, button, 10, Fade(Palette::Cream, chosen ? alpha : alpha / 14));
        Text(g, text, 10, true, AsFloat(button), (int)(alpha * (chosen ? 1 : 0.7f)), StringAlignmentCenter,
             chosen ? Palette::Body : Palette::Cream);
    };

    Folders::Look look = Folders::Settings();
    const wchar_t* labels[] = { L"Animation", L"Icon grid", L"Corners" };
    const wchar_t* firsts[] = { L"On", L"2 \u00D7 2", L"Round" };
    const wchar_t* seconds[] = { L"Off", L"3 \u00D7 3", L"Sharp" };
    bool first[] = { look.animate, look.grid == 2, look.rounded };
    for (int row = 0; row < 3; row++)
    {
        Text(g, labels[row], 11.5f, false, RectF(left, (80 + row * 28.0f) * u, 140 * u, 22 * u), alpha, StringAlignmentNear);
        pill(FolderChoice(row, false), firsts[row], first[row]);
        pill(FolderChoice(row, true), seconds[row], !first[row]);
    }
    pill(FolderButton(false), L"New folder", false);
    if (!Folders::MenuRegistered()) pill(FolderButton(true), L"Add to right-click New", false);
}

void Island::ClickFolders(POINT at)
{
    Folders::Look look = Folders::Settings();
    bool changed = false;
    for (int row = 0; row < 3; row++)
        for (int i = 0; i < 2; i++)
        {
            if (!FolderChoice(row, i == 1).Contains(at.x, at.y)) continue;
            if (row == 0) look.animate = i == 0;
            if (row == 1) look.grid = i == 0 ? 2 : 3;
            if (row == 2) look.rounded = i == 0;
            changed = true;
        }
    if (changed) Folders::Change(look);
    if (FolderButton(false).Contains(at.x, at.y)) Folders::NewFolder();
    if (FolderButton(true).Contains(at.x, at.y) && !Folders::MenuRegistered()) Folders::RegisterMenu();
    Render();
}

Rect Island::TabSwitch(int row) const { return Box(Inner - 66, 82.0f + row * 28, 66, 22); }

// The tabs that can be left out. Their order is changed in the row itself.
void Island::DrawTabChoices(Graphics& g, int alpha)
{
    const wchar_t* names[] = { L"Football", L"Sites" };
    bool on[] = { Tabs::Football(), Tabs::Sites() };
    for (int row = 0; row < 2; row++)
    {
        Rect button = TabSwitch(row);
        Text(g, names[row], 11.5f, false, AsFloat(Box(0, 82.0f + row * 28, 160, 22)), alpha, StringAlignmentNear);
        Fill(g, button, 10, Fade(Palette::Cream, on[row] ? alpha : alpha / 14));
        Text(g, on[row] ? L"On" : L"Off", 10, true, AsFloat(button), (int)(alpha * (on[row] ? 1 : 0.7f)), StringAlignmentCenter,
             on[row] ? Palette::Body : Palette::Cream);
    }
    Text(g, L"Off: hidden, no alerts, and nothing is fetched", 9.5f, false, AsFloat(Box(0, 140, Inner, 16)), (int)(alpha * 0.55f),
         StringAlignmentCenter);
    Text(g, L"Drag the tabs above to reorder them", 9.5f, true, AsFloat(Box(0, 157, Inner, 16)), (int)(alpha * 0.8f),
         StringAlignmentCenter);
}

void Island::ClickTabChoices(POINT at)
{
    if (TabSwitch(0).Contains(at.x, at.y))
    {
        Tabs::SetFootball(!Tabs::Football());
        Football::SetOn(Tabs::Football());
        Widgets::Refresh();
    }
    if (TabSwitch(1).Contains(at.x, at.y))
    {
        Tabs::SetSites(!Tabs::Sites());
        pulse.SetOn(Tabs::Sites());
    }
    Render();
}

Rect Island::WidgetChoice(int kind) const { return Box(Inner - 66, 80.0f + kind * 28, 66, 22); }

// What the desktop widget holds. With nothing on there is no widget.
void Island::DrawWidgets(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft();
    for (int i = 0; i < Widgets::Offered(); i++)
    {
        bool on = Widgets::Chosen(i);
        Text(g, Widgets::Names[i], 11.5f, false, RectF(left, (80 + i * 28.0f) * u, 160 * u, 22 * u), alpha,
             StringAlignmentNear);
        Fill(g, WidgetChoice(i), 10, Fade(Palette::Cream, on ? alpha : alpha / 14));
        Text(g, on ? L"On" : L"Off", 10, true, AsFloat(WidgetChoice(i)), (int)(alpha * (on ? 1 : 0.7f)),
             StringAlignmentCenter, on ? Palette::Body : Palette::Cream);
    }
    bool blocked = Widgets::Blocked();
    Text(g, blocked ? L"Turn off Auto arrange icons (Desktop > View)" : L"Drag to move, corner to resize, scroll to switch",
         9.5f, false, AsFloat(Box(0, 82.0f + Widgets::Offered() * 28, Inner, 16)), (int)(alpha * (blocked ? 1 : 0.55f)), StringAlignmentCenter,
         blocked ? Palette::Amber : Palette::Cream);
}

void Island::ClickWidgets(POINT at)
{
    for (int i = 0; i < Widgets::Offered(); i++)
        if (WidgetChoice(i).Contains(at.x, at.y)) Widgets::Choose(i, !Widgets::Chosen(i));
    Render();
}
