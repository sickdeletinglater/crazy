# crazy

A small, native Windows memory optimizer. It trims process working sets, purges
the standby memory list, watches RAM use, and lives in the notification area.
The UI is a frameless claymorphism window drawn with Direct2D; there is no web
view, no installer and no runtime dependency.

![The Crazy window](docs/screenshot.png)

Windows 10/11 x64, about 680 KB, no runtime to install. Release builds are built
by GitHub Actions on every push.

## Features

| Area | What it does |
| --- | --- |
| Clean memory | Empties every working set it may touch (`K32EmptyWorkingSet`), flushes modified pages and purges standby memory (`NtSetSystemInformation`), then reports the freed bytes. |
| Live gauge | `GlobalMemoryStatusEx` every second while visible: percent, used GB and total GB in a clay ring. |
| Tray | Close or minimize hides the window. Tooltip shows live `%` RAM. Right-click: Open, Clean memory now, Pause auto-clean, Restart as administrator, Quit. Balloon when a hidden clean finishes. |
| Startup | Toggle writes or removes `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\Crazy`. |
| Start hidden | Adds `--hidden` to the Run command so sign-in opens straight into the tray. |
| Timed clean | Every 5–240 minutes, optional. |
| Threshold clean | When RAM use passes 60–95 %, with a 1–120 minute cooldown so it cannot loop. |
| Games | Auto-clean is held while a known game runs, and the app can clean once the last game closes. See below. |
| Settings | Persisted to `%APPDATA%\Crazy\settings.json` on every change. |

## Games

**Don't clean during a game** holds both automatic rules while a game is open.
The interval countdown starts again when the game closes, so a clean never lands
mid-session. A manual clean still works.

A process counts as a game if any of these is true:

1. Its exe name is in the built-in table (`src/core/GameTitles.inc`, about 260
   games across Steam, Epic, Riot, Blizzard, EA, Ubisoft, Rockstar, FromSoftware,
   Bethesda and the usual indie titles).
2. Its name ends in `-Win64-Shipping.exe`, `-Win32-Shipping.exe` or
   `-WinGDK-Shipping.exe`. That is how Unreal Engine builds every game, so this
   one rule catches a large part of the modern PC library.
3. It runs from a store library: `\steamapps\common\`, `\Epic Games\`,
   `\GOG Games\`, `\XboxGames\`, `\itch\apps\` and a few more.
4. The files next to the exe give it away: `UnityPlayer.dll`,
   `GameAssembly.dll`, `steam_api64.dll`, `EOSSDK-Win64-Shipping.dll`,
   `Galaxy64.dll`, an `EasyAntiCheat` or `BattlEye` folder, or an Unreal
   `Content\Paks` / `Engine\Binaries` folder. These are the engine and store
   files a browser or an editor never has, so unknown indie games are caught as
   well. The check runs once per folder and the answer is kept.
5. The user adds it: **Add game** in the Games card picks one or more `.exe`
   files, which are stored in `%APPDATA%\Crazy\games.txt`. The × next to a name
   removes it.

Wallpaper Engine and the store clients themselves are excluded, because they
run all day from a games folder.

**Clean after game close** starts one clean as soon as the last game exits.

## Build

Requirements: Windows 10/11 x64, Visual Studio 2022 or newer with the
"Desktop development with C++" workload, CMake 3.20+ and Ninja.

```
build.bat Release build
build\crazy.exe
```

Manual build:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The CRT is static (`/MT`), so the exe runs on a clean machine. The Release exe
is about 680 KB. Only these libraries are linked: `user32 gdi32 shell32 ole32
advapi32 psapi dwmapi comdlg32 d2d1 d3d11 dxgi dwrite dcomp`. `ntdll` is
resolved at run time.

## How cleaning works

1. `Toolhelp32Snapshot` lists processes. Each one is opened with
   `PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_SET_QUOTA` and trimmed with
   `K32EmptyWorkingSet`. Protected or denied processes are counted, not forced.
2. `NtSetSystemInformation(SystemMemoryListInformation, MemoryPurgeStandbyList)`
   flushes the modified page list and returns cached file pages to free memory.
   This needs administrator rights. Without them the trim still works and the
   tray menu offers **Restart as administrator**.
3. `GlobalMemoryStatusEx` is sampled before and after. "Freed" is the drop in
   used physical memory.

The purge can take a few seconds on a large standby list. The button shows
"Cleaning..." and a small arc spins on the gauge until the worker thread
finishes.

## Resource behaviour

* Visible: one 1 s timer for the gauge, plus a 16 ms timer only while a press
  animation or a clean is running. D3D11 + Direct2D rendering, about 46 MB
  working set. The window is 680 x 660 and resizable.
* Hidden: the swap chain, D2D device and cached formats are released, the poll
  timer drops to 5 s (tray tooltip and game check only), and the process working
  set is trimmed. Before the game feature was added the hidden process measured
  **1.7 MB** working set and **23 MB** private.
* The process list is only walked when **Don't clean during a game** or
  **Clean after game close** is on, at most every 2 s while the window is open
  and every 5 s while it is hidden. Known names cost one string lookup; only
  unknown names pay for an image path and a folder check, and folder answers
  are cached.
* No file scanning, no background indexing, no network access.

## Safety

* Crazy never deletes files and never changes the registry except the single
  `Run` value that the "Launch on startup" toggle owns.
* The standby purge is a memory-manager request, not a forced kill. Nothing is
  terminated.
* The game guard only reads process names and image paths.
* Log: `%APPDATA%\Crazy\crazy.log`. Settings: `%APPDATA%\Crazy\settings.json`.
  Added games: `%APPDATA%\Crazy\games.txt`.

## Layout

```
CMakeLists.txt
build.bat                     MSVC environment + Ninja build
src/main.cpp                  entry point, single instance, --hidden
src/core/Common.*             strings, formatting, data dir, file log
src/core/MemoryCleaner.*      sampling, working-set trim, standby purge
src/core/Settings.*           settings.json read/write
src/core/Autostart.*          HKCU Run helper
src/core/GameGuard.*          game detection, user game list, file picker
src/core/GameTitles.inc       built-in game names and exclusions
src/ui/Renderer.*             D3D11 flip swap chain + DirectComposition + D2D
src/ui/Clay.*                 immediate-mode surface and clay widgets
src/ui/App.*                  window, messages, timers, auto-clean rules
src/ui/AppPaint.cpp           the whole window, drawn in one pass
src/ui/Tray.*                 Shell_NotifyIcon icon, tip, balloon, menu
src/ui/Theme.h                colours, radii, type scale
tools/screenshot.ps1          starts the app and saves a PNG of the window
tools/ui-test.ps1             click, drag and hide/show test helper
```

## Development flags

```
crazy.exe --hidden            start in the tray, no window
```

## License

MIT, see [LICENSE](LICENSE).

## Limitations

* Standby purge requires elevation. Without it the app trims working sets only.
* The purge is synchronous inside the worker; on machines with tens of GB of
  standby memory it can take 5–15 seconds before the result appears.
* Detection is a best effort. A game that is not listed, not built by Unreal,
  not inside a known library and not shipped with a Unity, Steam or Epic file
  can still slip through. Add it by hand and it stays detected.
* Java-edition Minecraft is not detected, because it runs as `javaw.exe`.
* Windows 11 gets DWM rounded corners. Windows 10 shows square corners.
* The timed and threshold rules share one poll timer, so an automatic clean can
  start up to 5 s late while the window is hidden.

yes ai was used to assist making this, mostly with the ui. if you don't like that don't use it 
