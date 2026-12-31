<p align="center">
  <img src="src/kento.ico" width="96" alt="Kento's cat face">
</p>

<h1 align="center">Kento</h1>

<p align="center"><b>Phone-style folders for your Windows Desktop, with a cat that keeps you company.</b></p>

<p align="center">
  Drag your shortcuts and files into a folder and they really move in.<br>
  The Desktop gets tidy, and a small native cat at the top of the screen watches you do it.
</p>

<p align="center">
  <a href="https://github.com/BitPawLab/kento-desktop-companion/actions/workflows/build.yml"><img src="https://github.com/BitPawLab/kento-desktop-companion/actions/workflows/build.yml/badge.svg" alt="Build and tests"></a>
  <a href="https://github.com/BitPawLab/kento-desktop-companion/releases"><img src="https://img.shields.io/github/v/release/BitPawLab/kento-desktop-companion?include_prereleases" alt="Latest release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-green" alt="MIT license"></a>
  <img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D6" alt="Windows 10 and 11">
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C" alt="C++17">
  <img src="https://img.shields.io/badge/UI-Win32%20%2B%20GDI%2B-555555" alt="Win32 and GDI+">
</p>

<p align="center">
  <a href="https://github.com/BitPawLab/kento-desktop-companion/releases/latest"><b>Download</b></a> ·
  <a href="#see-it">See it</a> ·
  <a href="#features">Features</a> ·
  <a href="#privacy">Privacy</a>
</p>

<p align="center">
  <img src="docs/demo.gif" width="800" alt="A tour of Kento: a folder opens, two shortcuts are dragged into it, the icons slide to make room, the folder is deleted and everything returns to the Desktop, the cat shows hearts, three notifications arrive one after another, the island shows Claude Code sessions and settings, and the desktop widget changes pages">
</p>

<p align="center"><sub>Drawn by Kento's own code on a made-up Desktop, so the names, readings and messages are examples.</sub></p>

## See it

### Folders, like on a phone

Click once and it opens over its icon. Drag things in, move them around and the others slide to make room. **Delete folder** puts everything back on the Desktop.

<p align="center">
  <img src="docs/folder.png" width="360" alt="An open Kento folder holding five apps">
</p>

### A bar, an island and a widget

The bar keeps the time and your PC's readings in sight. Hover the cat and the island opens. A sticky note and your internet speed can sit on the Desktop.

<p align="center">
  <img src="docs/overview.png" alt="Kento's bar across the top of the screen, the island open on its settings, and a sticky note widget">
</p>

### A face that reacts

It follows your pointer, shows hearts when stroked and falls asleep when you leave. Pick one of [five faces](#the-face).

---

## Contents

- [See it](#see-it)
- [Features](#features)
- [Why I built it](#why-i-built-it)
- [Download](#download)
- [Running it](#running-it)
- [The face](#the-face)
- [Folders](#folders)
- [The island](#the-island)
- [Alerts](#alerts)
- [Desktop widget](#desktop-widget)
- [Claude Code status](#claude-code-status)
- [Updates](#updates)
- [Removing Kento](#removing-kento)
- [How much it uses](#how-much-it-uses)
- [Privacy](#privacy)
- [Code signing policy](#code-signing-policy)
- [Popup helper (ASUS laptops)](#popup-helper-asus-laptops)
- [Building it](#building-it)
- [Project layout](#project-layout)
- [Credits](#credits)
- [License](#license)

## Features

| | |
|---|---|
| **Folders** | Phone-style folders on the Desktop that really hold what you put in them |
| **Face** | A cat at the top of the screen. Its eyes follow the pointer and change with what the PC is doing. Five faces |
| **Top bar** | Date, time, network name, RAM, CPU and battery |
| **Island** | Opens from the face: a file shelf, music controls and settings |
| **Alerts** | App and website notifications on the island |
| **Desktop widget** | A sticky note and internet speed in one stack |
| **Claude Code status** | A bonus if you use it: see what every session is doing and when one needs you. Nothing to set up |
| **Extras** | Lid, screen and sleep times; football scores and site checks, both off until you switch them on |

Built with plain C++, Win32 and GDI+. No frameworks to install.

**Fixes come first,** and a small feature now and then. Ideas for later wait in [`IDEAS.md`](IDEAS.md).

## Why I built it

It all comes from being annoyed. Windows has no top bar. Checking RAM and CPU means opening Task Manager, a few steps every time. And a folder on the Desktop opens File Explorer, instead of just being a simple folder like on a phone.

- **Why a cat?** I like cats, that's all. I wanted it to react to me, just to keep me company.
- **Why do folders really hold the files?** I wanted my shortcuts in one place without the work of setting up folders first. Just make it easier.
- **Why C++?** An earlier version was in C#. I moved to C++ to make it better and able to do more.
- **What was hardest?** The design, hehe.
- **What's next?** For now I want a stable version that everyone can enjoy. Later, Kento gets an update when I need something, while still thinking of the other people who use it.

## Download

Get the zip from the [releases page](https://github.com/BitPawLab/kento-desktop-companion/releases), unpack it to a folder you will keep, and run `bin\Kento.exe`. Its SHA-256 checksum is attached next to it. See the [Code signing policy](#code-signing-policy).

The programs are **not code-signed**, so Windows SmartScreen may block the first run. If you trust the download, choose **More info > Run anyway**, or build it yourself as below.

## Running it

```bat
bin\Kento.exe
```

The bar docks to the top of the primary screen. The date and time are on the left, the readings on the right (a bolt on the battery means plugged in), and hovering the face in the middle opens the island.

Right-click the tray icon for **Start with Windows**, **Face** and **Exit**. Startup is a sign-in task named `Kento (user)`, which starts sooner than a registry `Run` entry. The task and the folder file type are registered again at every launch, so **after renaming or moving the project folder, run `bin\Kento.exe` once**, and press **Connect again** on the Claude tab if you use it.

## The face

<p align="center">
  <img src="docs/faces.png" width="360" alt="The five faces to choose from">
</p>

| Expression | When |
|---|---|
| Hearts | You stroke it: move the pointer left and right over it a few times |
| Round eyes and mouth | A file is dragged onto it |
| Happy | You plug in, Claude finishes, or a file lands on the shelf |
| Wide awake | Claude needs you |
| Crossed eyes | Battery at 10% or less |
| Frown | No internet |
| Worried | A site is down, RAM 90% or more, or battery 20% or less |
| Narrowed | CPU at 80% or more |
| Swaying | Music is playing |
| Yawn | Now and then between midnight and 5 |
| Asleep | 2 minutes without input |

A small crossed mouth means the microphone is off.

Island text with emoji or other scripts (in notifications, names and so on) is shown in colour with Windows' own fonts.

## Folders

Phone-style folders on the Desktop. What you put in a folder **moves** into it, so there is never a second copy. Kento has to be running for them to open.

| To | Do this |
|---|---|
| Make a folder | Right-click the Desktop > **New > Kento Folder**, or **New folder** on the island's Folders tab |
| Open | Click it once. It opens over its icon |
| Close | Click elsewhere, switch to another window, press Esc or the cross |
| Add | Drag a shortcut, file or folder from the Desktop onto it. Hold it there and the folder springs open, and you can drop it where you want it |
| Start something | Click it, or right-click > **Open** |
| Rearrange | Drag it to another spot inside the folder. The others slide to make room |
| Take something out | Drag it to the Desktop, or right-click > **Move to Desktop** |
| Rename | Click the name at the top (or F2), type, Enter. Esc cancels. Renaming the Desktop icon works too |
| Rename something inside | Right-click > **Rename**, type under the icon, Enter. Esc cancels. It keeps its place |
| Remove a folder | Right-click its name or an empty space inside it > **Delete folder**. Its contents go back to the Desktop. If something is open in another program, nothing is deleted and Kento tells you what to close |
| Delete its Desktop icon instead | Its contents come back to the Desktop. A file open in another program follows once it is closed |

- Only things on the Desktop, or in another Kento folder, are accepted. A folder cannot go inside a folder.
- The right-click menus inside a folder (Open, Rename, Move to Desktop; Rename folder, Delete folder) are Kento's own. The Desktop's menu is Windows'.
- Renaming something inside renames the real file in `Kento Folders`. For a shortcut only the shortcut changes, not what it points to. Characters Windows does not allow in names are ignored.
- A file renamed in File Explorer shows its new name the next time the folder opens, but moves to the end.
- A name already taken gets a number; nothing is overwritten.
- Moving a shortcut that all Windows accounts share asks for permission.
- If **Kento Folder** is missing from the New menu, press **Add to right-click New** on the Folders tab (it asks for permission once). Signing out and in may be needed before it appears.
- Moving a `.kfolder` file off the Desktop counts as removing it.

### Where things are kept

| What | Where |
|---|---|
| The folder itself (its name and icon) | `Name.kfolder` on the Desktop |
| What is inside | `%USERPROFILE%\Kento Folders\<id>\` |
| Order inside each folder | `%LOCALAPPDATA%\Kento\folders\<id>.order` |
| Folder settings | `%LOCALAPPDATA%\Kento\folders.txt` |

- **Do not delete `Kento Folders` by hand:** it holds the real shortcuts and files.
- If the Desktop is synced by OneDrive, the `.kfolder` files sync but the contents do not, as they are outside it.
- The file type is registered under `Software\Classes\.kfolder` and `Kento.Folder` (per user, and for the computer for the New menu).

## The island

<p align="center">
  <img src="docs/football.png" width="360" alt="The island's Football tab, one of the two you can switch on">
</p>

The row has a tab for each thing you check (Claude, Shelf and Music, plus Sites and Football if you switch them on) and a gear for the settings (Face, Power, Alerts, Folders, Widgets, Updates, Tabs). Click a tile on the gear page to open it; click its name in the row to go back. If the tabs no longer fit, scroll the row with the wheel or touchpad.

- **Music:** whatever Windows' media controls report, with its picture, previous, play/pause and next. Asked for only while the tab is open.
- **Claude:** what every Claude Code session on this PC is doing. See [below](#claude-code-status).
- **Shelf:** drag up to four files onto the eyes; drag them out to copy, or press the cross to remove. Originals are never moved.
- **Face:** pick the face.
- **Alerts:** see below.
- **Folders:** animation, icon grid and corners, plus **New folder**. See below.
- **Volume, microphone, brightness and keyboard backlight (ASUS):** the keys show a level in the island, and the Windows and ASUS popups are hidden while it does.
- **Power:** lid, power button, screen-off and sleep times, separately for battery and charger. It changes the current Windows power plan.
- **Tabs:** switches for Football and Sites. To change the order, drag a tab along the row; the gear stays last. Off means the tab is hidden, sends no alerts and fetches nothing. Both start off; if you already used them in an older version they stay on.
- **Football:** one club's matches in its league and in every cup it is in this season (a button for each): the live or next match and both sides' scorers. It opens on whichever plays next. The table and the results are on the desktop widget. **Change** picks another club from eight leagues. With **Goal alerts** on, the island opens when a goal goes in. From ESPN's public feed, which needs no account but is not officially supported; asked every 15 minutes, and every 30 seconds around a match; which cups, every 6 hours. Endpoint notes: [Public-ESPN-API](https://github.com/ethanwheatthin/Public-ESPN-API). Saved in `%LOCALAPPDATA%\Kento\football.txt`.
- **Sites:** checked once a minute; two misses count as down. Edit `%LOCALAPPDATA%\Kento\sites.txt` (or press **Edit list** in the island: Tab moves, Ctrl+Backspace clears a field, Enter saves, Esc cancels): name, space, address, up to four. Saving applies it at once.

## Alerts

Notifications from apps and browser websites can appear on the island. The list is alphabetical, grouped by first letter, and scrolls with the mouse wheel or touchpad. Every button shows the current setting.

| Button | Meaning |
|---|---|
| **Shows** | `Title`: the notification's heading only. `Full`: its text too. Per app. |
| **Island** | Whether it appears on the island. New apps start off; WhatsApp starts on. |
| **Popup** | Windows' own bottom-right banner. One switch for a whole browser. |
| **5 sec** | How long an alert stays: 3, 5 or 8 seconds. |

- Apps are listed once Windows has had a notification from them; websites once one of theirs is stored. Apps with no name on record appear after their next notification.
- Windows notifications for the app (or browser) must be on. The island stays hidden while something is full screen. Alerts that arrive together, or while it is busy or hidden, wait and are shown one after another (the newest 30).
- It reads the Windows notification store read-only (`alerts.cpp`). That layout is undocumented, so a Windows update could break it; the island then stays quiet.
- Settings are in `%LOCALAPPDATA%\Kento\alerts.txt`.

## Desktop widget

<p align="center">
  <img src="docs/widget.png" width="360" alt="The desktop widget showing a league table">
</p>

One widget on the Desktop holding a stack, like an iPhone's. Choose what is in it on the island (gear > **Widgets**); with nothing chosen there is no widget.

- It takes whole cells of the Desktop's icon grid, like a folder does. Icons in the way are moved to the nearest free cells (one dropped there later moves within a few seconds), and go back when the widget leaves or is switched off. **Auto arrange icons** must be off.
- **Scroll** over it to move through the stack. **Drag** it to move it. Drag the bottom-right corner to resize it (170 to 420 units).
- **Sticky note:** click to type; click elsewhere or press Esc to finish. Saved in `%LOCALAPPDATA%\Kento\note.txt`.
- **League table** and **Results** (with Football switched on)**:** the club chosen on the Football tab. Click a page to move to the next competition; Results starts with all of them together.
- **Internet speed:** download and upload on the real network cards. **Today** counts only while Kento runs and this page is chosen.

## Claude Code status

A bonus for people who use [Claude Code](https://claude.com/claude-code). The **Claude** tab lists every session running on this PC under your account, whichever program started it: a terminal, an editor or another app. There is nothing to set up. The island also opens when Claude needs you or has finished.

| State | Meaning |
|---|---|
| **needs you** | It waits for your permission or an answer. These come first |
| **working** | It is busy |
| **finished** | It has finished since Kento started |
| **idle** | It is open and has nothing to do |
| **running** | An older version, which does not say more |

- Kento reads the small file each session keeps about itself in `%USERPROFILE%\.claude\sessions` (or `CLAUDE_CONFIG_DIR`). That layout is undocumented, so an update of Claude Code could change it. Seen working with version 2.1.355.
- Sessions in WSL, on another computer or in the cloud are not shown.
- **Connect** is only for older versions that show as **running** or not at all. It adds four hooks (`Notification`, `Stop`, `UserPromptSubmit`, `SessionEnd`) to Claude Code's `settings.json`; your other hooks and the file's layout stay as they are. **Disconnect** takes out Kento's own hooks and nothing else.
- The file as it was before the last change is kept beside it as `settings.json.kento-backup`. A file that is not valid JSON is left alone.
- Prompts and replies are never stored.

## Updates

Kento asks GitHub for a newer release shortly after it starts, then once a day. When there is one, the island says so, and a small orange dot stays beside the face. Nothing is installed until you choose **Update and restart**; **Later** leaves it for now.

The **Updates** tile behind the gear has **Check now** and a switch for the automatic check. A release is only installed when it is signed with Kento's own key and the download matches it. Kento must be in the `bin` folder it was unpacked to.

The new files are copied first and swapped in by renaming, so an update that fails or is cut off leaves a Kento that starts. One instant remains: if the power goes between the last two renames, `bin` can hold `Kento.exe.old` but no `Kento.exe`. Rename `Kento.exe.old` to `Kento.exe` and start it.

## Removing Kento

Your files come first: what is in a Kento folder lives outside the Desktop.

1. With Kento **running**, delete each Kento folder on the Desktop. Wait a few seconds: its contents come back to the Desktop. When `%USERPROFILE%\Kento Folders` is empty, everything is back. A file open in another program follows once it is closed.
2. If you connected Claude Code, press **Disconnect** on the Claude tab.
3. Right-click the tray icon, untick **Start with Windows**, then choose **Exit**.
4. If you installed the popup helper, run `helper\uninstall.ps1` as administrator.
5. Delete the folder you unpacked Kento to, and `%LOCALAPPDATA%\Kento` (its settings and your sticky note).

What stays is the registration of the folder type, which does nothing without Kento: `.kfolder` and `Kento.Folder` under `HKEY_CURRENT_USER\Software\Classes`, and under `HKEY_LOCAL_MACHINE\Software\Classes` if you used **Add to right-click New**.

## How much it uses

| | Kento 0.4.0 |
|---|---|
| Memory of its own (private working set) | 19 MB |
| Memory including what it shares with other programs (working set) | 59 MB |
| Processor | 2.0% of one core, 0.25% of the whole processor |
| Program size | 0.9 MB |

Measured on 31 December 2026 on a Ryzen 3 7320U (8 threads) with Windows 11, over 68 seconds of ordinary use with the island closed, soon after starting. Football, Sites and the widget settings were those of a real user, with Football and Sites on. Memory is the average of 11 readings of Windows' own counters; processor time is what Windows charged to `Kento.exe`. One PC and one run, so take it as a rough size.

## Privacy

Kento has no telemetry. It keeps its settings in `%LOCALAPPDATA%\Kento`.

It goes online only to:

- look for a new release of Kento (can be turned off on the Updates page)
- check the sites you list, once a minute, if you switched Sites on
- fetch football scores from `site.api.espn.com`, if you switched Football on and chose a club

On your PC it reads the Windows notification store (read-only, for alerts) and what Windows reports as playing. The music's picture is read only while the Music tab is open.

## Code signing policy

Releases are **not code-signed**.

- Each release zip has its SHA-256 checksum attached, to check that the download is complete and unchanged.
- Updates installed by Kento must be signed with Kento's own key; see [Updates](#updates). This is not Windows code signing.
- Author and maintainer: [Bergas Bintang](https://github.com/BergasBintang).
- What Kento sends and reads is described under [Privacy](#privacy).

## Popup helper (ASUS laptops)

Hiding the ASUS popups needs `helper\popup-helper.cpp`, a small administrator program. Build, then run `helper\install.ps1` as administrator; `helper\uninstall.ps1` removes it.

## Building it

- Windows 10 or 11 (developed on Windows 11)
- [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) with the C++ workload and a Windows SDK

```bat
build.cmd
```

The tools are found automatically; otherwise set `VSTOOLS` to their folder. Exit Kento before rebuilding.

`test.cmd` builds and runs the tests in `tests\`. They work in a temporary folder and never touch your Desktop, so Kento can keep running. GitHub runs both on every push.

## Project layout

C++, Win32 and GDI+, in `src\`:

- `bar.cpp` the bar, tray menu and launch; `startup.cpp` the sign-in task.
- `island.cpp` the island window and input, `island_face.cpp` outline and eyes, `island_tabs.cpp` the tabs, `island_levels.cpp` and `levels.cpp` volume and brightness.
- `folders.cpp` the folders' files, icons, settings and registration; `folder_popup.cpp` the open folder; `folder_mouse.cpp` clicks and drags on the Desktop; `folder_drop.cpp` what can be dropped on a folder.
- `alerts.cpp` notifications.
- `update.cpp` looking for and installing releases; `island_update.cpp` its page; `version.h` the version number.
- `widgets.cpp` the desktop widget's window and pages; `space.cpp` its room on the icon grid.
- `island_football.cpp` and `football.cpp` the club; `island_music.cpp` the Music tab, `media.cpp` what is playing.
- `claude.cpp`, `sites.cpp` (with `watch.h`) Claude Code sessions, site checks and drop shelf; `editor.cpp` the site list editor.
- `tabs.cpp` the order of the tabs and which of the optional ones are on; `claude_setup.cpp` Connect and Disconnect for Claude Code.
- `system.cpp`, `power.cpp` readings and power settings.
- `shapes.cpp`, `icons.cpp`, `faces.cpp`, `fonts.cpp` drawing; `richtext.cpp` emoji and other scripts (DirectWrite).
- `kento.ico` the app icon (the cat face).

The tests are in `tests\`: `folders_test.cpp`, `update_test.cpp`, `drag_test.cpp`, `claude_test.cpp`, `claude_setup_test.cpp`, `tabs_test.cpp` and what they share, `harness.h`.

## Credits

Made by [Bergas Bintang](https://github.com/BergasBintang) at [BitPawLab](https://github.com/BitPawLab), with help from Claude (Anthropic).

- Folders follow the design of [Prysm Folder](https://github.com/Peteboii/Prysm-Folder) by Peteboii (MIT)
- Icon shapes follow [Lucide](https://lucide.dev) (ISC, parts MIT)
- [Nunito](https://fonts.google.com/specimen/Nunito) font (SIL Open Font License, `fonts/OFL.txt`)
- ESPN endpoint notes: [Public-ESPN-API](https://github.com/ethanwheatthin/Public-ESPN-API). The feed is not officially supported, and reaching it without an account does not grant permission to use it: check ESPN's terms

Third-party licences are in [`THIRD-PARTY-NOTICES.txt`](THIRD-PARTY-NOTICES.txt).

## License

Kento is released under the [MIT License](LICENSE). Bundled and borrowed work keeps its own licence: see [Credits](#credits).
