// Volume, microphone and brightness in the island, in place of the Windows popup.
#include "island.h"

// Called with the eyes, about 12 times a second.
void Island::WatchLevels()
{
    bool speaker = audio.SpeakerChanged(), microphone = audio.MicrophoneChanged();
    if (microphone) ShowLevel(audio.Microphone());
    else if (speaker) ShowLevel(audio.Speaker());
    // Asking the ASUS driver costs far more than the other two, so it is asked less often.
    ULONGLONG now = GetTickCount64();
    if (now - backlightAsked >= 500)
    {
        backlightAsked = now;
        if (backlight.Changed()) ShowLevel(backlight.Now());
    }
}

void Island::BrightnessIs(int percent)
{
    // Plugging the charger in or out also moves the brightness; that is not worth a popup.
    bool plugged = ReadPowerStatus().plugged;
    if (plugged != wasPlugged) powerChanged = GetTickCount64();
    bool changed = brightness >= 0 && percent != brightness && GetTickCount64() - powerChanged > 3000;
    brightness = percent;
    if (changed) ShowLevel({ LevelKind::Brightness, percent, false });
}

void Island::ShowLevel(const Level& now)
{
    // While full screen the island is hidden, so the Windows popup is left alone.
    if (editing || hovering || !IsWindowVisible(window)) return;
    level = now;
    PutBack(); // the level takes its place for a moment
    hasNotice = false;
    levelUntil = GetTickCount64() + 1600;
    SetTimer(window, 4, 15, nullptr);
    KeepPopupAway();
    Wake();
    Render();
}

// The Windows popup lingers longer than the island does, so it stays hidden a while after.
void Island::KeepPopupAway()
{
    if (GetTickCount64() < levelUntil + 2500) SystemPopup::Hide();
    else
    {
        KillTimer(window, 4);
        SystemPopup::Restore();
    }
}

bool Island::Levelling() const { return GetTickCount64() < levelUntil; }

void Island::DrawLevel(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u, middle = 59 * u;
    bool keyboard = level.kind == LevelKind::Keyboard;
    wchar_t icon = keyboard ? L'\uE765'
                 : level.kind == LevelKind::Brightness ? L'\uE706'
                 : level.kind == LevelKind::Microphone ? (level.muted ? L'\uF781' : L'\uE720')
                 : (level.muted || level.percent == 0 ? L'\uE74F' : L'\uE767');
    // The microphone is only on or off, so it gets words and no bar.
    if (level.kind == LevelKind::Microphone)
    {
        float x = left + width / 2 - 62 * u;
        Draw::Icon(g, Segment{ icon }, x, middle, u * 1.15f, Fade(level.muted ? Palette::Alarm : Palette::Cream, alpha));
        Text(g, level.muted ? L"Microphone off" : L"Microphone on", 13, true,
             RectF(x + 26 * u, middle - 11 * u, 130 * u, 22 * u), alpha, StringAlignmentNear);
        return;
    }
    Draw::Icon(g, Segment{ icon }, left + 6 * u, middle, u * 1.15f, Fade(Palette::Cream, alpha));

    RectF value(left + width - 66 * u, middle - 11 * u, 62 * u, 22 * u);
    std::wstring text = keyboard ? (level.muted ? L"Off" : L"Level " + std::to_wstring((level.percent * KeyboardLight::Steps + 99) / 100))
                      : level.muted ? L"Muted" : std::to_wstring(level.percent) + L"%";
    Text(g, text, 12.5f, true, value, alpha, StringAlignmentFar, level.muted && !keyboard ? Palette::Alarm : Palette::Cream);

    float x = left + 36 * u, length = width - 36 * u - 72 * u, height = 6 * u;
    Draw::Gauge(g, x, middle - height / 2, length, height, level.muted ? 0 : level.percent);
}
