// The eyes in the middle of the bar. Hovering them opens an island with more detail.
//   island.cpp       the window: placing, animating, mouse, keys, drag and drop
//   island_face.cpp  the outline, the face and what the eyes are saying
//   island_tabs.cpp  the open island: tabs and their contents
#pragma once
#include "alerts.h"
#include "common.h"
#include "draw.h"
#include "editor.h"
#include "folders.h"
#include "levels.h"
#include <deque>
#include <memory>
#include "system.h"
#include "watch.h"

class Island
{
public:
    void Create(HWND owner);
    void Place(const RECT& bar, float screenScale);
    void Update(const std::vector<Segment>& latest);
    void Redraw() { Render(); }
    void SetOnTop(bool onTop);      // hidden while something is full screen
    void Close();                   // leaves Windows as it was found

    // Drag and drop (called by the drop target).
    void DragArrived();
    void DragStillHere() { surprisedUntil = GetTickCount64() + 1200; Wake(); }
    void Dropped(const std::vector<std::wstring>& paths);

private:
    friend struct IslandTest;       // tests/drag_test.cpp

    // Sizes are in 100%-scale units and multiplied by the screen scale when drawn.
    static constexpr float NotchWidth = 170, OpenWidth = 340, OpenHeight = 246, NoticeHeight = 96, LevelHeight = 80;
    static constexpr float Shoulder = 16, Overflow = 40, Pad = 16, Inner = OpenWidth - 2 * Pad;

    // The row holds the tabs up to Settings, the gear; the ones after it are pages behind the gear.
    // A new thing to check goes before Settings, a new settings page at the end. This is not the order in the
    // row, which is yours to choose (tabs.cpp).
    enum class Tab { Sites, Claude, Shelf, Music, Football, Settings, Face, Power, Alerts, Folders, Widgets, Updates, Tabs };
    static const int Gear = (int)Tab::Settings;
    static const int StripCount = Gear + 1;
    static const int PageCount = (int)Tab::Tabs - Gear;
    static const int PagesPerRow = 4;
    static const int AlertRows = 5, SessionRows = 5;
    enum class Mood { Calm, Happy, Worried, Busy, Sleepy, Alert, Love, Surprised, Dizzy, Sad, Vibing, Yawning };

    HWND window = nullptr;
    float scale = 1, barHeight = 40;
    // The window's picture, kept between frames.
    HDC canvas = nullptr;
    HBITMAP canvasPicture = nullptr;
    void* canvasPixels = nullptr;
    SIZE canvasSize = {};
    bool shownClosed = false;           // the window shows the closed island, so only that needs redrawing
    std::vector<Segment> segments;

    // Animation: 0 = notch, 1 = open island.
    float progress = 0, velocity = 0;
    float tall = NoticeHeight;          // current open height
    float away = 0;                     // seconds the pointer has been outside
    float reveal[StripCount] = {};      // how far each tab's name has slid out, 0-1
    float stripScroll = 0;              // how far the row is scrolled, when the tabs do not all fit
    float slide[StripCount] = {};       // how far each tab still is from its place, after the order changed
    int held = -1;                      // the tab under a mouse press
    bool dragging = false;              // it has been moved, so letting go is no click
    float heldX = 0, heldAt = 0;        // where it was pressed, and where its left edge is now; in units
    POINT heldFrom = {};
    bool follow = true;                 // keep the chosen tab in view; off once you scroll yourself
    bool animating = false, opening = false, hovering = false;
    LARGE_INTEGER lastStep = {};

    // Eyes.
    POINT look = {};                    // pupil offset, in tenths of a unit
    ULONGLONG nextBlink = 0, happyUntil = 0;
    ULONGLONG loveUntil = 0, surprisedUntil = 0, yawnUntil = 0, nextYawn = 0;
    int beat = 0;                       // which way the face leans to the music
    LONG strokeAt = 0;                  // petting: where the pointer last turned
    int strokeWay = 0, strokes = 0;
    ULONGLONG strokedAt = 0;
    bool shushed = false;               // the microphone is off
    bool blinking = false, wasPlugged = false, unseen = false; // unseen: Claude waits, not looked at yet
    Mood mood = Mood::Calm;

    // Contents.
    Tab tab = Tab::Claude;
    int pointed = -1;                   // tab under the pointer
    bool editing = false;
    SiteDraft draft;
    std::vector<ClaudeSession> sessions;
    SitePulse pulse;
    ::Alerts alerts;
    int alertTop = 0, alertWheel = 0;   // first row shown, and wheel movement not yet used
    std::wstring alertNote;
    Shelf shelf;
    std::unique_ptr<Bitmap> art;        // the picture of the song that is playing
    unsigned artTrack = 0;
    int overMusic = -1;                 // the music button under the pointer
    bool picking = false;               // choosing a football club
    int browsing = 0, teamTop = 0, teamWheel = 0;
    int competition = -1;               // the one shown; -1 follows the next match
    News notice;
    bool hasNotice = false;
    ULONGLONG noticeUntil = 0;
    static const size_t Held = 30;      // news kept waiting at most; the oldest go first
    std::deque<News> queued;            // news not shown yet, oldest first
    int pressed = -1;                   // shelf item under a mouse press
    POINT pressedAt = {};
    long long rules[PowerRuleCount] = {};
    bool onBattery = false;             // which side of the Power tab is shown
    std::wstring powerWarning;
    std::wstring claudeWarning;
    int sessionTop = 0, sessionWheel = 0;

    // Volume, microphone and brightness, shown in place of the Windows popup.
    Audio audio;
    KeyboardLight backlight;
    ULONGLONG backlightAsked = 0;
    Level level = {};
    ULONGLONG levelUntil = 0, powerChanged = 0;
    int brightness = -1;
    HHOOK keys = nullptr;
    HPOWERNOTIFY brightnessNotice = nullptr;

    // island_levels.cpp
    static LRESULT CALLBACK VolumeKeys(int code, WPARAM wParam, LPARAM lParam);
    void WatchLevels();
    void BrightnessIs(int percent);
    void ShowLevel(const Level& now);
    void KeepPopupAway();
    bool Levelling() const;
    void DrawLevel(Graphics& g, int alpha);

    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);

    // island.cpp
    void MouseMove(POINT at, bool leftDown);
    void MouseDown(POINT at);
    void MouseUp();
    void DragTab(POINT at);
    void Rearrange();                   // gives the dragged tab the place it is over
    void DropTab();
    void ClickEditor(POINT at);
    bool ClickPower(POINT at);
    void ClickAlerts(POINT at);
    void ScrollAlerts(int wheel);
    std::vector<int> AlertLines() const; // an app's index, or -1 - index for the letter above it
    bool KeyDown(WPARAM key);
    void DragOut(size_t index);
    void Wake();
    void Step();
    bool SlideTabs(float seconds);
    void Select(Tab next);
    bool Shown(int i) const;            // false for a tab that was left out
    bool ScrollTabs(POINT at, int wheel);
    void Listen();
    void Announce(const News& news);    // shows it, after whatever is already waiting
    void ShowNext();                    // the next one, once the island is free for it
    void PutBack();                     // the one showing was cut short: it goes first next time
    void ReadPower();
    bool Noticing() const;
    float WantedHeight() const;
    bool Canvas(SIZE size);             // makes the picture; false if Windows cannot
    void Render();

    // island_face.cpp
    void Watch();
    Mood Feel(ULONGLONG now, const Power& power) const;
    void Stroke(ULONGLONG now);
    void Mouth(Graphics& g, float centre, float middle, const Color& ink);
    RectF Shape() const;
    void DrawOutline(Graphics& g, const RectF& shape);
    void DrawClosed(Graphics& g, const RectF& shape);
    void Eyes(Graphics& g, float x, float y, const Color& ink);

    // island_tabs.cpp: where things are, in window pixels
    int Width() const;
    float PanelLeft() const;            // left edge of the open island's content
    Rect Box(float x, float y, float width, float height) const; // x from that edge, all in units
    float TabWidth(int i) const;        // in units
    float TabStart(int i) const;
    float StripRoom() const;            // width left of the gear
    float StripOverflow() const;        // how much of the row does not fit
    Rect TabButton(int i) const;
    int TabAt(POINT at) const;          // -1 if none
    Rect PageSlot(int i) const;
    Rect EditButton() const;
    Rect FieldBox(int i) const;
    Rect DraftButton(bool save) const;
    Rect ShelfSlot(int i) const;
    Rect CloseButton(int i) const;
    Rect FaceSlot(int i) const;
    Rect SourceButton(bool battery) const;
    Rect PowerButton(int row, int choice) const;
    Rect MessageButton(int row) const;
    Rect SecondsButton() const;
    Rect AlertButton(int row, bool popup) const;
    Rect FolderChoice(int row, bool second) const;
    Rect FolderButton(bool menu) const;
    void DrawFolders(Graphics& g, int alpha);
    void ClickFolders(POINT at);
    Rect TabSwitch(int row) const;
    void DrawTabChoices(Graphics& g, int alpha);
    void ClickTabChoices(POINT at);
    int SessionsShown() const;
    float SessionsFoot() const;         // the line under them
    std::wstring ConnectLink() const;   // what it offers; empty for nothing
    void ScrollSessions(int wheel);
    void ClickSessions(POINT at);
    Rect WidgetChoice(int kind) const;
    void DrawWidgets(Graphics& g, int alpha);
    void ClickWidgets(POINT at);

    // island_update.cpp
    Rect UpdateButton(bool second) const;
    Rect AutomaticButton() const;
    void DrawUpdates(Graphics& g, int alpha);
    void ClickUpdates(POINT at);

    // island_tabs.cpp: drawing
    void DrawOpen(Graphics& g, const RectF& shape, int alpha);
    void DrawNotice(Graphics& g, int alpha);
    void DrawTabs(Graphics& g, int alpha);
    void DrawTab(Graphics& g, int i, int alpha);
    void DrawSettings(Graphics& g, int alpha);
    void DrawSites(Graphics& g, int alpha);
    void DrawEditor(Graphics& g, int alpha);
    void DrawInput(Graphics& g, int index, const Rect& box, int alpha);
    void DrawSessions(Graphics& g, int alpha);
    void DrawShelf(Graphics& g, int alpha);

    // island_music.cpp
    PointF MusicButton(int i) const;
    int MusicButtonAt(POINT at) const;  // -1 if none
    void LoadArt(const std::vector<unsigned char>& bytes);
    void DrawMusic(Graphics& g, int alpha);

    // island_football.cpp
    Rect ClubButton() const;
    Rect GoalButton() const;
    Rect LeagueArrow(bool next) const;
    Rect TeamSlot(int i) const;
    Rect CupButton(int i, int count) const;
    void DrawFootball(Graphics& g, int alpha);
    void ClickFootball(POINT at);
    void ScrollTeams(int wheel);
    void DrawFaces(Graphics& g, int alpha);
    void DrawPower(Graphics& g, int alpha);
    void DrawAlerts(Graphics& g, int alpha);
    void Text(Graphics& g, const std::wstring& text, float size, bool bold, const RectF& area, int alpha,
              StringAlignment align, const Color& colour = Palette::Cream);
    void Fill(Graphics& g, const Rect& box, float radius, const Color& colour);
    void Dot(Graphics& g, float x, float y, const Color& colour, int alpha);
};
