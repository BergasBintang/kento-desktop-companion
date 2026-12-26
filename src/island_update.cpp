// The Updates page behind the gear.
#include "island.h"
#include "update.h"
#include "version.h"

namespace {
    RectF Area(const Rect& r) { return RectF((float)r.X, (float)r.Y, (float)r.Width, (float)r.Height); }
}

Rect Island::UpdateButton(bool second) const { return Box(second ? 126.0f : 0.0f, 168, second ? 70.0f : 118.0f, 24); }
Rect Island::AutomaticButton() const { return Box(Inner - 66, 80, 66, 22); }

void Island::DrawUpdates(Graphics& g, int alpha)
{
    float u = scale;
    auto pill = [&](const Rect& button, const wchar_t* text, bool chosen) {
        Fill(g, button, 10, Fade(Palette::Cream, chosen ? alpha : alpha / 14));
        Text(g, text, 10, true, Area(button), (int)(alpha * (chosen ? 1 : 0.7f)), StringAlignmentCenter,
             chosen ? Palette::Body : Palette::Cream);
    };
    auto line = [&](float y, const std::wstring& text, float size, bool bold, float strength, const Color& colour) {
        Text(g, text, size, bold, Area(Box(0, y, Inner, 16)), (int)(alpha * strength), StringAlignmentNear, colour);
    };

    bool automatic = Update::Automatic();
    Text(g, L"Check when Kento starts", 11.5f, false, Area(Box(0, 80, Inner - 72, 22)), alpha, StringAlignmentNear);
    pill(AutomaticButton(), automatic ? L"On" : L"Off", automatic);

    Update::State now = Update::Now();
    std::wstring version = L"Kento " + Widen(KENTO_VERSION);
    switch (now.phase)
    {
    case Update::Phase::Idle:
        line(112, version, 13, true, 1, Palette::Cream);
        pill(UpdateButton(false), L"Check now", false);
        break;
    case Update::Phase::Checking:
        line(112, L"Checking\u2026", 13, true, 1, Palette::Cream);
        break;
    case Update::Phase::Current:
        line(112, version + L" is the newest version", 13, true, 1, Palette::Good);
        pill(UpdateButton(false), L"Check again", false);
        break;
    case Update::Phase::Available:
        line(108, L"Kento " + now.version + L" is ready", 13, true, 1, Palette::Amber);
        for (size_t i = 0; i < now.notes.size(); i++) line(126 + i * 13.0f, now.notes[i], 10, false, 0.7f, Palette::Cream);
        pill(UpdateButton(false), L"Update and restart", true);
        if (!now.later) pill(UpdateButton(true), L"Later", false);
        break;
    case Update::Phase::Downloading:
        line(112, L"Downloading " + now.version + L": " + std::to_wstring(now.percent) + L"%", 13, true, 1, Palette::Cream);
        Fill(g, Box(0, 138, Inner, 6), 3, Fade(Palette::Cream, alpha / 10));
        if (now.percent > 0) Fill(g, Box(0, 138, Inner * now.percent / 100.0f, 6), 3, Fade(Palette::Cream, alpha));
        break;
    case Update::Phase::Installing:
        line(112, L"Installing " + now.version, 13, true, 1, Palette::Cream);
        line(132, L"Kento restarts in a moment", 10.5f, false, 0.7f, Palette::Cream);
        break;
    case Update::Phase::Failed:
        line(112, now.problem, 11.5f, true, 1, Palette::Alarm);
        line(130, L"Your Kento stays as it is", 10, false, 0.6f, Palette::Cream);
        pill(UpdateButton(false), L"Try again", false);
        break;
    }
}

void Island::ClickUpdates(POINT at)
{
    Update::State now = Update::Now();
    if (AutomaticButton().Contains(at.x, at.y)) Update::SetAutomatic(!Update::Automatic());
    bool waiting = now.phase == Update::Phase::Idle || now.phase == Update::Phase::Current || now.phase == Update::Phase::Failed;
    if (UpdateButton(false).Contains(at.x, at.y))
    {
        if (waiting) Update::Check();
        else if (now.phase == Update::Phase::Available) Update::Install();
    }
    else if (UpdateButton(true).Contains(at.x, at.y) && now.phase == Update::Phase::Available) Update::Later();
    Render();
}
