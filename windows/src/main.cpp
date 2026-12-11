#include "state.h"
#include "floating_ball.h"
#include "main_window.h"
#include "git_sync.h"
#include "sound.h"
#include "resource.h"

#include <gdiplus.h>
#include <commctrl.h>
#include <shellapi.h>

#define IDT_FULLSCREEN_TIMER 3001
#define IDM_TRAY_TOGGLE_BALL 6001
#define IDM_TRAY_OPEN_APP    6002
#define IDM_TRAY_QUIT        6003

struct AppRuntime {
    AppState state;
    HWND mainHwnd = nullptr;
    HWND ballHwnd = nullptr;
    NOTIFYICONDATAW nid = {};
    HICON trayIcon = nullptr;
    bool hiddenByFullscreen = false;
};

static void UpdateGlobalHotkey(AppRuntime* rt) {
    UnregisterHotKey(rt->mainHwnd, HOTKEY_INCREMENT_ID);
    if (rt->state.settings.globalHotkeyEnabled) {
        RegisterHotKey(rt->mainHwnd, HOTKEY_INCREMENT_ID,
                       rt->state.settings.hotkeyModifiers | MOD_NOREPEAT,
                       rt->state.settings.hotkeyVk);
    }
}

static bool IsForegroundWindowFullscreen(HWND ballHwnd, HWND mainHwnd) {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == ballHwnd || fg == mainHwnd) return false;
    if (IsIconic(fg)) return false;

    // Never treat any window of our own process (e.g., dialogs, menus) as fullscreen
    DWORD fgPid = 0;
    GetWindowThreadProcessId(fg, &fgPid);
    if (fgPid == GetCurrentProcessId()) return false;

    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 64);
    if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 ||
        wcscmp(cls, L"Shell_TrayWnd") == 0 || wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
        return false;
    }

    // Normal maximized windows have WS_CAPTION and leave the taskbar visible;
    // true borderless/F11 fullscreen windows do not have WS_CAPTION.
    LONG style = GetWindowLongW(fg, GWL_STYLE);
    if ((style & WS_CAPTION) == WS_CAPTION) {
        return false;
    }

    RECT fgRc = {};
    if (!GetWindowRect(fg, &fgRc)) return false;

    HMONITOR hMon = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMon, &mi)) return false;

    return fgRc.left <= mi.rcMonitor.left &&
           fgRc.top <= mi.rcMonitor.top &&
           fgRc.right >= mi.rcMonitor.right &&
           fgRc.bottom >= mi.rcMonitor.bottom;
}

static void ShowTrayMenu(AppRuntime* rt) {
    HMENU hMenu = CreatePopupMenu();
    const wchar_t* ballLabel = rt->state.settings.ballVisible ? L"Close Floating Ball" : L"Open Floating Ball";
    AppendMenuW(hMenu, MF_STRING, IDM_TRAY_TOGGLE_BALL, ballLabel);
    AppendMenuW(hMenu, MF_STRING, IDM_TRAY_OPEN_APP, L"Open App");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, IDM_TRAY_QUIT, L"Quit");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(rt->mainHwnd);
    UINT cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                              pt.x, pt.y, 0, rt->mainHwnd, nullptr);
    DestroyMenu(hMenu);

    if (cmd == IDM_TRAY_TOGGLE_BALL) {
        PostMessageW(rt->mainHwnd, WM_APP_TOGGLE_BALL, 0, 0);
    } else if (cmd == IDM_TRAY_OPEN_APP) {
        PostMessageW(rt->mainHwnd, WM_APP_OPEN_MAIN, 0, 0);
    } else if (cmd == IDM_TRAY_QUIT) {
        PostMessageW(rt->mainHwnd, WM_APP_QUIT_APP, 0, 0);
    }
}

static LRESULT CALLBACK AppSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam,
                                        UINT_PTR /*uIdSubclass*/, DWORD_PTR dwRefData) {
    auto* rt = (AppRuntime*)dwRefData;

    switch (msg) {
        case WM_APP_OPEN_MAIN:
            ShowWindow(hwnd, SW_SHOWNORMAL);
            SetForegroundWindow(hwnd);
            return 0;

        case WM_APP_TOGGLE_BALL:
            rt->state.settings.ballVisible = !rt->state.settings.ballVisible;
            rt->hiddenByFullscreen = false;
            SaveConfig(rt->state);
            SetFloatingBallVisible(rt->ballHwnd, rt->state.settings.ballVisible);
            if (rt->state.settings.ballVisible) {
                UpdateFloatingBall(rt->ballHwnd);
            }
            RefreshMainWindow(hwnd);
            return 0;

        case WM_APP_RELOAD_HOTKEY:
            UpdateGlobalHotkey(rt);
            return 0;

        case WM_HOTKEY:
            if (wParam == HOTKEY_INCREMENT_ID) {
                PostMessageW(hwnd, WM_APP_INCREMENT, 0, 0);
                return 0;
            }
            break;

        case WM_APP_TRAY_ICON:
            if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
                PostMessageW(hwnd, WM_APP_OPEN_MAIN, 0, 0);
            } else if (lParam == WM_RBUTTONUP) {
                ShowTrayMenu(rt);
            }
            return 0;

        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED && rt->state.settings.ballVisible &&
                rt->state.settings.ballAlwaysOnTop && !rt->hiddenByFullscreen) {
                SetWindowPos(rt->ballHwnd, HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            break;

        case WM_ACTIVATEAPP:
            if (rt->state.settings.ballVisible && rt->state.settings.ballAlwaysOnTop && !rt->hiddenByFullscreen) {
                SetWindowPos(rt->ballHwnd, HWND_TOPMOST, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
            break;

        case WM_TIMER:
            if (wParam == IDT_FULLSCREEN_TIMER) {
                if (rt->state.settings.autoHideFullscreen && rt->state.settings.ballVisible) {
                    bool fs = IsForegroundWindowFullscreen(rt->ballHwnd, rt->mainHwnd);
                    if (fs && !rt->hiddenByFullscreen) {
                        rt->hiddenByFullscreen = true;
                        SetFloatingBallVisible(rt->ballHwnd, false, true);
                    } else if (!fs && rt->hiddenByFullscreen) {
                        rt->hiddenByFullscreen = false;
                        SetFloatingBallVisible(rt->ballHwnd, true, false);
                    }
                } else if (rt->hiddenByFullscreen) {
                    rt->hiddenByFullscreen = false;
                    if (rt->state.settings.ballVisible) {
                        SetFloatingBallVisible(rt->ballHwnd, true, false);
                    }
                }
            }
            break;

        case WM_APP_QUIT_APP:
            SaveConfig(rt->state);
            if (rt->state.goalsDirty && rt->state.settings.gitSyncEnabled) {
                SaveGoalsToFile(rt->state);
            }
            Shell_NotifyIconW(NIM_DELETE, &rt->nid);
            UnregisterHotKey(hwnd, HOTKEY_INCREMENT_ID);
            if (rt->ballHwnd) DestroyWindow(rt->ballHwnd);
            DestroyWindow(hwnd);
            PostQuitMessage(0);
            return 0;
    }

    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, LPWSTR, int nCmdShow) {
    // Single instance guard
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"TallyCounter_Windows_SingleInstance_Mutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"TallyCounterMainWindow", L"Tally Counter");
        if (existing) {
            PostMessageW(existing, WM_APP_OPEN_MAIN, 0, 0);
        }
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    Gdiplus::GdiplusStartupInput gdiInput;
    ULONG_PTR gdiToken = 0;
    Gdiplus::GdiplusStartup(&gdiToken, &gdiInput, nullptr);

    InitSoundEngine();

    auto* rt = new AppRuntime();
    LoadConfig(rt->state);
    LoadGoalsFromFile(rt->state, true);

    rt->mainHwnd = CreateMainAppWindow(hInstance, &rt->state, &rt->ballHwnd);
    rt->ballHwnd = CreateFloatingBallWindow(hInstance, rt->mainHwnd, &rt->state);

    SetWindowSubclass(rt->mainHwnd, AppSubclassProc, 1, (DWORD_PTR)rt);
    UpdateGlobalHotkey(rt);
    SetTimer(rt->mainHwnd, IDT_FULLSCREEN_TIMER, 500, nullptr);

    // Setup System Tray Icon
    rt->trayIcon = CreateTallyAppIcon(rt->state.settings.ringColor, 32);
    rt->nid.cbSize = sizeof(NOTIFYICONDATAW);
    rt->nid.hWnd = rt->mainHwnd;
    rt->nid.uID = 1;
    rt->nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    rt->nid.uCallbackMessage = WM_APP_TRAY_ICON;
    rt->nid.hIcon = rt->trayIcon;
    wcscpy_s(rt->nid.szTip, L"Tally Counter");
    Shell_NotifyIconW(NIM_ADD, &rt->nid);

    ShowWindow(rt->mainHwnd, nCmdShow);
    UpdateWindow(rt->mainHwnd);

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (rt->trayIcon) DestroyIcon(rt->trayIcon);
    delete rt;

    Gdiplus::GdiplusShutdown(gdiToken);
    if (hMutex) CloseHandle(hMutex);
    return (int)msg.wParam;
}
