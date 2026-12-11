# Tally Counter (Windows)

A minimal, zero-bloat native C++ tally counter for Windows. **No tracking, no ads, no subscriptions, no login.** It does one thing extremely well: fast, distraction-free counting with a floating always-on-top ball and plain-text goal syncing.

## Use Cases

- **Habit & Daily Rep Tracking** — Track push-ups, hydration, reading pages, or Pomodoro intervals from a subtle floating overlay without switching windows.
- **Inventory & Warehouse Auditing** — Count stock, boxes, or items with single clicks or global hotkeys while keeping spreadsheets or ERP software in focus.
- **Lab, Research & QA Tallying** — Log sample observations, defect counts, or event occurrences in real time with custom step sizes (`+1`, `+5`, `+10`, `+50`, `+100`).
- **Event Attendance & Footfall** — Fast click or Space/Enter counting with optional anti-bounce protection to prevent accidental double-counts.
- **Mindfulness & Personal Practice** — Quiet, cycle-aware daily counting (100-count cycles with automatic color shifts) or long-term multi-goal tracking.

## Features

### Two Modes: Daily & Goals
- **Daily Mode**: Independent daily counter with a 100-count circular progress ring ("lenta"). Passing 100 wraps into a new cycle, shifts the ring color, and displays the cycle count. Resettable anytime.
- **Goal Mode**: Track one or multiple long-term goals (e.g., `260,000`, `520,000`) stored in a human-readable `.txt` file.

### Plain-Text Storage & Private Git Sync
Goals are stored in a simple `.txt` file that you can edit in any text editor:
```txt
# Comments with # or // are preserved and ignored
// Format: <Goal Name> : <Goal Count>/<Goal>
Main Goal : 12450/260000
Long Term : 40000/520000
```
- **Local-first**: Works completely offline out of the box (`%APPDATA%\TallyCounter\goals.txt`), or point it to any `.txt` file.
- **Optional Git Sync**: Point it to a `.txt` inside a local clone of your private GitHub repository. Changes are batched locally and pushed every 15 seconds when dirty (never on every click), with `git pull --rebase --autostash` and live file watching for external edits.

### Floating Ball Overlay
- **Left Click**: Increment by configured step (`+1` by default).
- **Middle Click**: Decrement by configured step.
- **Drag**: Move anywhere on screen (optional **Snap to Edge**, off by default).
- **Drag Border**: Resize smoothly between `56px` and `260px`.
- **Right Click**: Context menu with `Daily`, `Goals` (with submenu for multiple goals and truncated active goal name), `Open the app`, and `Close` (hides the ball while staying in the system tray).
- **Inactivity Fade**: Lowers opacity when idle and restores on hover or click.
- **Auto-Hide in Fullscreen**: Automatically hides when a fullscreen app or video is active.

### Main App & Customization (Gear Icon)
- **Looks**: Custom Ball, Ring, Gradient End, and Text colors; Ring styles (Solid, Glow, Segmented, Thin, Gradient); custom Ring thickness, Ball size, Glass sheen & specular rim, Drop shadow; Text layouts & scale; Dark / Light / Midnight / AMOLED themes; optional background image with dimming slider; active & idle opacity sliders, customizable inactivity fade delay timer, and fade speed.
- **Behavior**: Custom step size, Floating Ball & Main Window Always-on-Top toggles, click pulse halo animation, optional Snap to Edge (with snap distance), optional Anti-Bounce (with delay slider), Fullscreen auto-hide, Space/Enter when focused, and configurable **Global Hotkey** (`Ctrl+Alt+Space`, `Ctrl+Shift+Space`, `F8`–`F10`).
- **Sounds**: Soft Tick, Wooden Click, Crystal Pop, System Beep, or custom `.wav` files for taps and 50/100 milestones.
- **System Tray**: Closing (`X`) minimizes to the system tray. Right-click the tray icon to toggle the floating ball, open the app, or quit.

## Building from Source (Windows / MSYS2 UCRT64)

Requirements: MSYS2 `g++` (UCRT64) and `windres` (all dependencies are standard Windows system libraries).

```bat
cd windows
build.bat
```

Output: `windows\build\TallyCounter.exe` (standalone static executable, zero external DLLs).
