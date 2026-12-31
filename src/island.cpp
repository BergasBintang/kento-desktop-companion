// The island's window: placing, animating, mouse, keys, drag and drop.
#include "island.h"
#include "football.h"
#include "media.h"
#include "tabs.h"
#include "update.h"
#include "widgets.h"
#include <shlobj.h>
#include <shlguid.h>

namespace {
    const UINT_PTR AnimationTimer = 1, EyesTimer = 2, NewsTimer = 3, PopupTimer = 4;
    HWND keyTarget = nullptr; // where the volume keys are reported
    const UINT VolumeKey = WM_APP + 2;

    // Lets files be dragged onto the island.
    class DropTarget : public IDropTarget
    {
    public:
        explicit DropTarget(Island* owner) : island(owner) {}

        STDMETHODIMP QueryInterface(REFIID id, void** result) override
        {
            if (id != IID_IUnknown && id != IID_IDropTarget) { *result = nullptr; return E_NOINTERFACE; }
            *result = static_cast<IDropTarget*>(this);
            return S_OK;
        }
        // Lives as long as the program, so it is never counted or freed.
        STDMETHODIMP_(ULONG) AddRef() override { return 2; }
        STDMETHODIMP_(ULONG) Release() override { return 1; }

        STDMETHODIMP DragEnter(IDataObject* data, DWORD, POINTL, DWORD* effect) override
        {
            FORMATETC files = Files();
            hasFiles = data->QueryGetData(&files) == S_OK;
            island->DragArrived();
            *effect = hasFiles ? DROPEFFECT_COPY : DROPEFFECT_NONE;
            return S_OK;
        }
        STDMETHODIMP DragOver(DWORD, POINTL, DWORD* effect) override
        {
            island->DragStillHere();
            *effect = hasFiles ? DROPEFFECT_COPY : DROPEFFECT_NONE;
            return S_OK;
        }
        STDMETHODIMP DragLeave() override { return S_OK; }
        STDMETHODIMP Drop(IDataObject* data, DWORD, POINTL, DWORD* effect) override
        {
            *effect = DROPEFFECT_NONE;
            FORMATETC format = Files();
            STGMEDIUM medium = {};
            if (data->GetData(&format, &medium) != S_OK) return S_OK;
            HDROP drop = (HDROP)medium.hGlobal;
            std::vector<std::wstring> paths;
            UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < count; i++)
            {
                wchar_t path[MAX_PATH] = L"";
                if (DragQueryFileW(drop, i, path, MAX_PATH)) paths.push_back(path);
            }
            ReleaseStgMedium(&medium);
            island->Dropped(paths);
            *effect = DROPEFFECT_COPY;
            return S_OK;
        }

    private:
        Island* island;
        bool hasFiles = false;
        static FORMATETC Files() { return { CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL }; }
    };
}

void Island::Create(HWND owner)
{
    WNDCLASSEXW kind = { sizeof kind };
    kind.lpfnWndProc = Proc;
    kind.hInstance = GetModuleHandleW(nullptr);
    kind.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    kind.lpszClassName = L"Kento.Island";
    RegisterClassExW(&kind);

    wasPlugged = ReadPowerStatus().plugged;
    nextBlink = GetTickCount64() + 3000;
    Tabs::Load();
    pulse.Start(Tabs::Sites());
    Football::Start(Tabs::Football());
    for (int i : Tabs::Order())
        if (Shown(i)) { tab = (Tab)i; break; } // the first one in the row

    // Layered (per-pixel transparency), tool window, never takes focus.
    CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kind.lpszClassName, L"",
                    WS_POPUP, 0, 0, 0, 0, owner, nullptr, kind.hInstance, this);
    static DropTarget target(this);
    RegisterDragDrop(window, &target);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    SetTimer(window, EyesTimer, 80, nullptr);
    SetTimer(window, NewsTimer, 500, nullptr);
    keyTarget = window;
    SystemPopup::Prepare();
    keys = SetWindowsHookExW(WH_KEYBOARD_LL, VolumeKeys, kind.hInstance, 0);
    brightnessNotice = RegisterPowerSettingNotification(window, &GUID_VIDEO_CURRENT_MONITOR_BRIGHTNESS,
                                                        DEVICE_NOTIFY_WINDOW_HANDLE);
}

void Island::Close()
{
    if (keys) UnhookWindowsHookEx(keys);
    if (brightnessNotice) UnregisterPowerSettingNotification(brightnessNotice);
    SystemPopup::Restore();
}

// Only the three volume keys are looked at; every key is passed straight on.
LRESULT CALLBACK Island::VolumeKeys(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN))
    {
        DWORD key = ((KBDLLHOOKSTRUCT*)lParam)->vkCode;
        if (key == VK_VOLUME_UP || key == VK_VOLUME_DOWN || key == VK_VOLUME_MUTE)
            PostMessageW(keyTarget, VolumeKey, 0, 0);
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

void Island::Place(const RECT& bar, float screenScale)
{
    scale = screenScale;
    barHeight = (bar.bottom - bar.top) / scale;
    int width = (int)((OpenWidth + 2 * Overflow) * scale);
    int height = (int)((OpenHeight + Overflow) * scale);
    SetWindowPos(window, nullptr, bar.left + (bar.right - bar.left - width) / 2, bar.top, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    Render();
}

void Island::Update(const std::vector<Segment>& latest)
{
    segments = latest;
    Render();
}

void Island::SetOnTop(bool onTop)
{
    if (!onTop) PutBack(); // not missed for something going full screen
    SetWindowPos(window, onTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    ShowWindow(window, onTop ? SW_SHOWNOACTIVATE : SW_HIDE);
}

LRESULT CALLBACK Island::Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE)
    {
        Island* island = (Island*)((CREATESTRUCTW*)lParam)->lpCreateParams;
        island->window = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)island);
    }
    Island* island = (Island*)GetWindowLongPtrW(window, GWLP_USERDATA);
    return island ? island->Handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT Island::Handle(UINT message, WPARAM wParam, LPARAM lParam)
{
    POINT at = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
    if (message == VolumeKey)
    {
        // Show it at once, even at 0 or 100 where nothing changes.
        audio.SpeakerChanged();
        ShowLevel(audio.Speaker());
        return 0;
    }
    switch (message)
    {
    case WM_POWERBROADCAST:
    {
        const POWERBROADCAST_SETTING* setting = (const POWERBROADCAST_SETTING*)lParam;
        if (wParam == PBT_POWERSETTINGCHANGE && setting->PowerSetting == GUID_VIDEO_CURRENT_MONITOR_BRIGHTNESS)
            BrightnessIs(*(const DWORD*)setting->Data);
        return TRUE;
    }
    case WM_TIMER:
        if (wParam == AnimationTimer) Step();
        else if (wParam == EyesTimer) { WatchLevels(); Watch(); }
        else if (wParam == PopupTimer) KeepPopupAway();
        else Listen();
        return 0;
    // Fully transparent pixels let the mouse through, so these arrive only over the shape.
    case WM_MOUSEMOVE: MouseMove(at, (wParam & MK_LBUTTON) != 0); return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: MouseDown(at); return 0;
    case WM_LBUTTONUP: MouseUp(); return 0;
    case WM_CAPTURECHANGED: DropTab(); return 0;
    case WM_SETCURSOR:
        if (overMusic < 0) break;
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
    {
        // Wheel positions are screen ones. Sideways movement counts the other way round.
        int wheel = GET_WHEEL_DELTA_WPARAM(wParam) * (message == WM_MOUSEHWHEEL ? -1 : 1);
        ScreenToClient(window, &at);
        if (!hovering || editing || ScrollTabs(at, wheel)) return 0;
        if (tab == Tab::Claude && message == WM_MOUSEWHEEL) ScrollSessions(wheel);
        if (tab == Tab::Alerts && message == WM_MOUSEWHEEL) ScrollAlerts(wheel);
        if (tab == Tab::Football && picking && message == WM_MOUSEWHEEL) ScrollTeams(wheel);
        return 0;
    }
    case WM_KEYDOWN:
        if (KeyDown(wParam)) return 0;
        break;
    case WM_CHAR:
        if (editing)
        {
            draft.Type(std::wstring(1, (wchar_t)wParam));
            Render();
        }
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void Island::MouseMove(POINT at, bool leftDown)
{
    Wake();
    if (held >= 0)
    {
        if (!leftDown) DropTab(); // let go where we could not see it
        else { DragTab(at); return; }
    }
    int under = TabAt(at), music = MusicButtonAt(at);
    if (under != pointed || music != overMusic) { pointed = under; overMusic = music; Render(); }

    if (pressed >= 0 && leftDown && pressed < (int)shelf.items.size() &&
        (abs(at.x - pressedAt.x) > GetSystemMetrics(SM_CXDRAG) || abs(at.y - pressedAt.y) > GetSystemMetrics(SM_CYDRAG)))
    {
        size_t index = pressed;
        pressed = -1;
        DragOut(index);
    }
}

// Copy only: the original stays where it is.
void Island::DragOut(size_t index)
{
    IShellItem* item = nullptr;
    if (FAILED(SHCreateItemFromParsingName(shelf.items[index].c_str(), nullptr, IID_PPV_ARGS(&item)))) return;
    IDataObject* data = nullptr;
    if (SUCCEEDED(item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data))))
    {
        DWORD effect = 0;
        SHDoDragDrop(window, data, nullptr, DROPEFFECT_COPY, &effect);
        data->Release();
    }
    item->Release();
}

void Island::MouseDown(POINT at)
{
    pressed = -1;
    if (progress < 0.95f || !hovering) return;

    int clicked = TabAt(at);
    if (clicked == Gear) { Select(Tab::Settings); return; }
    if (clicked >= 0)
    {
        // Opened when the button comes up again, unless it was dragged.
        Rect button = TabButton(clicked);
        held = clicked;
        heldFrom = at;
        heldX = (at.x - button.X) / scale;
        return;
    }
    if (editing) { ClickEditor(at); return; }

    switch (tab)
    {
    case Tab::Settings:
        for (int i = 0; i < PageCount; i++)
            if (PageSlot(i).Contains(at.x, at.y)) { Select((Tab)(Gear + 1 + i)); return; }
        break;
    case Tab::Sites:
        if (EditButton().Contains(at.x, at.y))
        {
            draft.Load();
            editing = true;
            // The island normally never takes the keyboard; it does while you edit.
            SetForegroundWindow(window);
            SetFocus(window);
            Wake();
        }
        break;
    case Tab::Music:
    {
        int button = MusicButtonAt(at);
        if (button >= 0) Media::Send((Media::Command)(button + 1));
        break;
    }
    case Tab::Football:
        ClickFootball(at);
        break;
    case Tab::Shelf:
        for (int i = 0; i < (int)shelf.items.size(); i++)
        {
            if (CloseButton(i).Contains(at.x, at.y)) { shelf.Remove(i); Render(); return; }
            if (ShelfSlot(i).Contains(at.x, at.y)) { pressed = i; pressedAt = at; return; }
        }
        break;
    case Tab::Face:
        for (int i = 0; i < Faces::Count; i++)
            if (FaceSlot(i).Contains(at.x, at.y)) { Faces::Choose((Face)i); Render(); return; }
        break;
    case Tab::Power:
        ClickPower(at);
        break;
    case Tab::Alerts:
        ClickAlerts(at);
        break;
    case Tab::Folders:
        ClickFolders(at);
        break;
    case Tab::Widgets:
        ClickWidgets(at);
        break;
    case Tab::Updates:
        ClickUpdates(at);
        break;
    case Tab::Tabs:
        ClickTabChoices(at);
        break;
    case Tab::Claude:
        ClickSessions(at);
        break;
    default:
        break;
    }
}

bool Island::Shown(int i) const
{
    return i == (int)Tab::Sites ? Tabs::Sites() : i == (int)Tab::Football ? Tabs::Football() : true;
}

void Island::MouseUp()
{
    pressed = -1;
    int clicked = dragging ? -1 : held;
    DropTab();
    if (clicked >= 0) Select((Tab)clicked);
}

void Island::DragTab(POINT at)
{
    if (!dragging)
    {
        if (abs(at.x - heldFrom.x) <= GetSystemMetrics(SM_CXDRAG)) return;
        dragging = true;
        follow = false;
        pointed = held;
        SetCapture(window); // still ours when the pointer leaves the island
    }
    heldAt = std::max(0.0f, std::min(StripRoom() - TabWidth(held), (at.x - PanelLeft()) / scale - heldX));
    Rearrange();
    Render();
}

// A tab gives way once the dragged one covers half of it.
void Island::Rearrange()
{
    for (bool moved = true; moved;)
    {
        moved = false;
        const std::vector<int>& order = Tabs::Order();
        int at = (int)(std::find(order.begin(), order.end(), held) - order.begin());
        float left = heldAt + stripScroll, right = left + TabWidth(held);
        for (int way : { -1, 1 })
        {
            int next = at + way;
            while (next >= 0 && next < Tabs::Count && !Shown(order[next])) next += way; // pass the hidden ones
            if (next < 0 || next >= Tabs::Count) continue;
            int other = order[next];
            float middle = TabStart(other) + TabWidth(other) / 2;
            if (way < 0 ? left >= middle : right <= middle) continue;
            float before = TabStart(other);
            for (int i = at; i != next; i += way) Tabs::Move(held, way);
            slide[other] += before - TabStart(other);
            moved = true;
            break;
        }
    }
}

void Island::DropTab()
{
    if (held < 0) return;
    int tabHeld = held;
    bool was = dragging;
    held = -1;
    dragging = false;
    if (!was) return;
    slide[tabHeld] = heldAt - (TabStart(tabHeld) - stripScroll); // from here it glides into its place
    if (GetCapture() == window) ReleaseCapture();
    Wake();
    Render();
}

void Island::Select(Tab next)
{
    tab = next;
    follow = true;
    alertNote.clear();
    claudeWarning.clear();
    if (tab == Tab::Alerts) { alerts.Refresh(); alertTop = alertWheel = 0; }
    editing = false;
    onBattery = !ReadPowerStatus().plugged;
    ReadPower();
    overMusic = -1;
    picking = false;
    competition = -1;
    Media::Watch(tab == Tab::Music);
    Wake();
    Render();
}

// The wheel over the row moves it along, when there is more than fits.
bool Island::ScrollTabs(POINT at, int wheel)
{
    float over = StripOverflow();
    if (over <= 0 || !Box(0, 44, Inner, 26).Contains(at.x, at.y)) return false;
    follow = false;
    stripScroll = std::max(0.0f, std::min(over, stripScroll - wheel * 38.0f / WHEEL_DELTA));
    Render();
    return true;
}

void Island::ClickEditor(POINT at)
{
    SetForegroundWindow(window);
    SetFocus(window);
    if (DraftButton(false).Contains(at.x, at.y)) editing = false;
    else if (DraftButton(true).Contains(at.x, at.y)) { if (draft.Save()) editing = false; }
    else
        for (int i = 0; i < SiteDraft::Fields; i++)
            if (FieldBox(i).Contains(at.x, at.y)) draft.Focus(i);
    Wake();
    Render();
}

bool Island::ClickPower(POINT at)
{
    if (SourceButton(true).Contains(at.x, at.y) || SourceButton(false).Contains(at.x, at.y))
    {
        onBattery = SourceButton(true).Contains(at.x, at.y) != FALSE;
        powerWarning.clear();
    }
    else
    {
        int row = -1, choice = -1;
        for (int r = 0; r < PowerRuleCount; r++)
            for (int i = 0; i < PowerRule::Choices; i++)
                if (PowerButton(r, i).Contains(at.x, at.y)) { row = r; choice = i; }
        if (row < 0) return false;
        const PowerRule& rule = PowerRules[row];
        powerWarning = rule.Write(onBattery, rule.values[choice]) ? L"" : L"Windows did not allow that";
    }
    ReadPower();
    Render();
    return true;
}

void Island::ClickAlerts(POINT at)
{
    std::vector<int> lines = AlertLines();
    if (SecondsButton().Contains(at.x, at.y)) alerts.NextSeconds();
    else
        for (int row = 0; row < AlertRows && alertTop + row < (int)lines.size(); row++)
        {
            if (lines[alertTop + row] < 0) continue;
            size_t index = lines[alertTop + row];
            const AlertSource& source = alerts.Sources()[index];
            if (MessageButton(row).Contains(at.x, at.y)) alerts.SetMessage(index, !source.message);
            if (AlertButton(row, false).Contains(at.x, at.y)) alerts.SetIsland(index, !source.island);
            if (AlertButton(row, true).Contains(at.x, at.y))
            {
                alerts.SetPopup(index, !alerts.Popup(index));
                // Windows has one popup switch for a whole browser.
                alertNote = source.site.empty() ? L"" : L"Popup covers the whole browser";
            }
        }
    Render();
}

// The list as shown: each first letter on a line of its own, then the apps under it.
std::vector<int> Island::AlertLines() const
{
    std::vector<int> lines;
    wchar_t letter = 0;
    const std::vector<AlertSource>& sources = alerts.Sources();
    for (int i = 0; i < (int)sources.size(); i++)
    {
        wchar_t first = sources[i].name.empty() ? L'#' : (wchar_t)towupper(sources[i].name[0]);
        if (!iswalpha(first)) first = L'#';
        if (first != letter) { letter = first; lines.push_back(-1 - i); }
        lines.push_back(i);
    }
    return lines;
}

// A wheel notch moves one row; a touchpad sends it in smaller pieces, which add up.
void Island::ScrollAlerts(int wheel)
{
    alertWheel += wheel;
    int rows = alertWheel / WHEEL_DELTA;
    if (rows == 0) return;
    alertWheel -= rows * WHEEL_DELTA;
    int last = std::max(0, (int)AlertLines().size() - AlertRows);
    alertTop = std::max(0, std::min(last, alertTop - rows));
    Render();
}

bool Island::KeyDown(WPARAM key)
{
    if (!editing) return false;
    bool control = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    if (key == VK_ESCAPE) editing = false;
    else if (key == VK_RETURN) { if (draft.Save()) editing = false; }
    else if (!draft.Press(key, control, shift, window)) return false;
    Wake();
    Render();
    return true;
}

void Island::DragArrived()
{
    tab = Tab::Shelf;
    follow = true;
    editing = false;
    surprisedUntil = GetTickCount64() + 1200;
    Wake();
}

void Island::Dropped(const std::vector<std::wstring>& paths)
{
    shelf.Add(paths);
    surprisedUntil = 0;
    happyUntil = GetTickCount64() + 2000;
    Render();
}

void Island::Wake()
{
    if (animating) return;
    animating = true;
    away = 0;
    QueryPerformanceCounter(&lastStep);
    SetTimer(window, AnimationTimer, 15, nullptr);
}

// Collects news from Claude Code and the site checks, and shows it in the island.
void Island::Listen()
{
    for (const News& item : ClaudeWatch::Read(sessions))
    {
        if (item.kind == L"waiting") unseen = true;
        else happyUntil = GetTickCount64() + 4000;
        Announce(item);
    }
    bool waiting = false;
    for (const ClaudeSession& s : sessions) waiting |= s.state == L"waiting";
    if (!waiting) unseen = false;
    if (tab == Tab::Claude && progress > 0) { sessionTop = std::min(sessionTop, std::max(0, (int)sessions.size() - SessionRows)); Wake(); Render(); }

    // What is playing is only asked for while it can be seen.
    bool listening = tab == Tab::Music && progress > 0;
    Media::Watch(listening);
    if (listening) Render();
    if (tab == Tab::Football && progress > 0) Render();
    if (tab == Tab::Updates && progress > 0) Render(); // the download moves on
    std::wstring newer;
    // Kept until the island is closed and free, so it is not missed.
    if (progress == 0 && !editing && Update::TakeNews(newer)) Announce({ L"update", L"Kento " + newer + L" is ready", L"Open to update, or choose Later" });
    if (Update::RestartReady()) PostMessageW(FindWindowW(L"Kento.Bar", nullptr), WM_CLOSE, 0, 0);
    News goal;
    while (Football::TakeNews(goal))
    {
        if (goal.kind == L"goal") happyUntil = GetTickCount64() + 6000;
        else surprisedUntil = GetTickCount64() + 4000;
        Announce(goal);
    }
    if (pulse.ReloadIfSaved()) Render();
    if (tab == Tab::Power && progress > 0) { ReadPower(); Render(); } // changes made in Windows itself
    News site;
    while (pulse.TakeNews(site)) Announce(site);
    for (const Alert& alert : alerts.TakeNews())
    {
        std::wstring line = alert.message && !alert.body.empty() ? alert.body : L"New on " + alert.name;
        Announce({ L"app", alert.title, line });
    }
    ShowNext(); // anything held back while the island was busy or hidden
}

void Island::Announce(const News& news)
{
    queued.push_back(news);
    if (queued.size() > Held) queued.pop_front();
    ShowNext();
}

void Island::PutBack()
{
    if (!Noticing()) return;
    queued.push_front(notice);
    hasNotice = false;
}

void Island::ShowNext()
{
    // One at a time; none while typing, looking, showing a level or hidden behind something full screen.
    if (queued.empty() || Noticing() || Levelling() || editing || hovering || !IsWindowVisible(window)) return;
    const News news = queued.front();
    queued.pop_front();
    notice = news;
    hasNotice = true;
    levelUntil = 0;
    if (news.kind != L"app")
    {
        tab = news.kind == L"update" ? Tab::Updates
            : news.kind == L"up" || news.kind == L"down" ? Tab::Sites
            : news.kind == L"goal" || news.kind == L"conceded" ? Tab::Football : Tab::Claude;
        competition = -1;
        follow = true;
    }
    int lasts = news.kind == L"app" ? alerts.Seconds() * 1000 : news.kind == L"waiting" || news.kind == L"down" || news.kind == L"update" || news.kind == L"goal" || news.kind == L"conceded" ? 8000 : 5000;
    noticeUntil = GetTickCount64() + lasts;
    Wake();
    Render(); // one following another leaves the island's shape as it was
}

void Island::ReadPower()
{
    for (int i = 0; i < PowerRuleCount; i++) rules[i] = PowerRules[i].Read(onBattery);
}

bool Island::Noticing() const { return hasNotice && GetTickCount64() < noticeUntil; }

float Island::WantedHeight() const
{
    if (Levelling()) return LevelHeight;
    if (Noticing()) return NoticeHeight;
    if (editing) return OpenHeight;
    if (tab == Tab::Football) return 218.0f;
    if (tab == Tab::Claude) return SessionsFoot() + 24;
    if (tab == Tab::Widgets) return 106.0f + Widgets::Offered() * 28;
    if (tab == Tab::Settings) return std::min(OpenHeight, 168.0f + (PageCount - 1) / PagesPerRow * 78);
    return tab == Tab::Alerts ? OpenHeight : tab == Tab::Power ? 238.0f : tab == Tab::Sites || tab == Tab::Folders || tab == Tab::Updates ? 204.0f : 186.0f;
}

// Moves each name a step towards shown or hidden. True while something still moves.
bool Island::SlideTabs(float seconds)
{
    bool moving = false;
    for (int i = 0; i < StripCount; i++)
    {
        float goal = std::min((int)tab, Gear) == i || i == pointed ? 1.0f : 0.0f;
        if (reveal[i] == goal) continue;
        reveal[i] += (goal - reveal[i]) * std::min(1.0f, seconds * 16);
        if (fabsf(goal - reveal[i]) < 0.02f) reveal[i] = goal;
        moving = true;
    }

    for (int i = 0; i < Gear; i++)
    {
        if (slide[i] == 0) continue;
        slide[i] -= slide[i] * std::min(1.0f, seconds * 16);
        if (fabsf(slide[i]) < 0.3f) slide[i] = 0;
        moving = true;
    }
    if (dragging)
    {
        // Held against either end, the row moves along.
        float over = StripOverflow(), width = TabWidth(held), way = heldAt <= 0 ? -1.0f : heldAt >= StripRoom() - width - 0.5f ? 1.0f : 0;
        float to = std::max(0.0f, std::min(over, stripScroll + way * 140 * seconds));
        if (to != stripScroll) { stripScroll = to; Rearrange(); moving = true; }
        return moving;
    }

    // Keep the chosen tab in view, and never scroll past either end.
    int chosen = (int)tab;
    if (follow && chosen < Gear)
    {
        float left = TabStart(chosen), right = left + TabWidth(chosen);
        stripScroll = std::max(right - StripRoom(), std::min(left, stripScroll));
    }
    stripScroll = std::max(0.0f, std::min(StripOverflow(), stripScroll));
    return moving;
}

void Island::Step()
{
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    float dt = std::min(0.033f, (float)(now.QuadPart - lastStep.QuadPart) / frequency.QuadPart);
    lastStep = now;

    RectF shape = Shape();
    RECT place;
    GetWindowRect(window, &place);
    int margin = (int)(6 * scale);
    Rect hit((int)(shape.X + 0.5f) + place.left - margin, (int)(shape.Y + 0.5f) + place.top - margin,
             (int)(shape.Width + 0.5f) + 2 * margin, (int)(shape.Height + 0.5f) + 2 * margin);
    POINT pointer;
    GetCursorPos(&pointer);
    bool inside = dragging || hit.Contains(pointer.x, pointer.y) != FALSE;
    if (inside)
    {
        away = 0;
        // A short notice stays small until you reach for it.
        if (!hovering) { shelf.Prune(); Media::Watch(tab == Tab::Music); }
        hovering = true;
        unseen = false;
    }
    else
    {
        pointed = overMusic = -1;
        if ((away += dt) > 0.25f) hovering = false;
    }
    ShowNext(); // straight after the last one, without closing in between
    opening = hovering || Noticing() || Levelling() || editing;
    if (hovering) { hasNotice = false; levelUntil = 0; }

    float wanted = WantedHeight();
    if (opening) tall = progress < 0.05f ? wanted : tall + (wanted - tall) * std::min(1.0f, dt * 14);

    // A slightly springy motion towards open or closed.
    float target = opening ? 1.0f : 0.0f;
    bool sliding = SlideTabs(dt);
    velocity += (260 * (target - progress) - 26 * velocity) * dt;
    progress += velocity * dt;

    if (!opening && fabsf(progress) < 0.002f && fabsf(velocity) < 0.02f)
    {
        progress = velocity = 0;
        animating = false;
        KillTimer(window, AnimationTimer);
    }
    // Once fully open and still, stop redrawing; the one-second update keeps it current.
    if (opening && fabsf(1 - progress) < 0.002f && fabsf(velocity) < 0.02f && fabsf(tall - WantedHeight()) < 0.5f)
    {
        if (progress == 1 && !sliding) return;
        progress = 1;
        velocity = 0;
    }
    Render();
}

bool Island::Canvas(SIZE size)
{
    if (canvasPicture && size.cx == canvasSize.cx && size.cy == canvasSize.cy) return true;
    if (!canvas && !(canvas = CreateCompatibleDC(nullptr))) return false;

    BITMAPINFO info = {};
    info.bmiHeader = { sizeof info.bmiHeader, size.cx, -size.cy, 1, 32, BI_RGB }; // top row first
    void* pixels = nullptr;
    HBITMAP picture = CreateDIBSection(canvas, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (!picture) return false;
    SelectObject(canvas, picture);
    if (canvasPicture) DeleteObject(canvasPicture);
    canvasPicture = picture;
    canvasPixels = pixels;
    canvasSize = size;
    shownClosed = false;
    return true;
}

// Draw the picture and hand it, transparency included, to Windows. Closed, the island is only a small
// part of the window, so once that is on screen only that part is drawn and handed over again.
void Island::Render()
{
    RECT place;
    if (!window || !GetWindowRect(window, &place)) return;
    SIZE size = { place.right - place.left, place.bottom - place.top };
    if (size.cx <= 0 || size.cy <= 0 || !Canvas(size)) return;

    RectF shape = Shape();
    bool closed = progress == 0;
    RECT changed = { 0, 0, size.cx, size.cy };
    if (closed && shownClosed)
        changed = { std::max(0L, (LONG)shape.X - 2), 0, std::min(size.cx, (LONG)shape.GetRight() + 3),
                    std::min(size.cy, (LONG)shape.GetBottom() + 3) };

    {
        Bitmap bitmap(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, (BYTE*)canvasPixels);
        Graphics g(&bitmap);
        g.SetClip(Rect(changed.left, changed.top, changed.right - changed.left, changed.bottom - changed.top));
        g.Clear(Color(0, 0, 0, 0));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        DrawOutline(g, shape);
        DrawClosed(g, shape);
        if (progress > 0.5f)
            DrawOpen(g, shape, (int)(255 * std::max(0.0f, std::min(1.0f, (progress - 0.5f) * 2))));
    }

    POINT position = { place.left, place.top }, origin = { 0, 0 };
    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UPDATELAYEREDWINDOWINFO update = { sizeof update, nullptr, &position, &size, canvas, &origin, 0, &blend, ULW_ALPHA, &changed };
    shownClosed = UpdateLayeredWindowIndirect(window, &update) != FALSE && closed;
}
