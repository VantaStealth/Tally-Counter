#include "main_window.h"
#include "floating_ball.h"
#include "git_sync.h"
#include "sound.h"
#include "resource.h"

#include <gdiplus.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <cmath>
#include <algorithm>
#include <vector>

using namespace Gdiplus;

#define IDT_SYNC_CHECK_TIMER 2001
#define IDT_MAIN_PULSE_TIMER 2002

enum class SettingsTab {
    Looks = 0,
    Behavior = 1,
    Sounds = 2,
    Storage = 3
};

enum {
    IDC_EDIT_CUSTOM_STEP = 5101,
    IDC_EDIT_GOALS_PATH,
    IDC_EDIT_NEW_GOAL_NAME,
    IDC_EDIT_NEW_GOAL_TARGET
};

enum {
    HIT_NONE = 0,
    HIT_GEAR = 1,
    HIT_TAB_DAILY,
    HIT_TAB_GOAL,
    HIT_BALL_TOGGLE,
    HIT_BIG_CIRCLE,
    HIT_DEC_BTN,
    HIT_RESET_DAILY,
    HIT_STEP_1,
    HIT_STEP_5,
    HIT_STEP_10,
    HIT_STEP_50,
    HIT_STEP_100,
    HIT_GOAL_PREV,
    HIT_GOAL_NEXT,
    HIT_STAB_LOOKS,
    HIT_STAB_BEHAVIOR,
    HIT_STAB_SOUNDS,
    HIT_STAB_STORAGE,
    HIT_SETTINGS_ROW_BASE = 1000
};

enum class RowKind {
    Section,
    Toggle,
    Slider,
    Choice,
    Color,
    ButtonPair,
    StepInput,
    PathBox,
    GoalAdder
};

enum SettingKey {
    SK_NONE = 0,
    SK_BALL_COLOR,
    SK_RING_COLOR,
    SK_GRAD_COLOR,
    SK_TEXT_COLOR,
    SK_RING_STYLE,
    SK_RING_THICKNESS,
    SK_BALL_SIZE,
    SK_GLASS_EFFECT,
    SK_BALL_SHADOW,
    SK_TEXT_LAYOUT,
    SK_TEXT_SCALE,
    SK_ACTIVE_OPACITY,
    SK_INACTIVITY_FADE,
    SK_INACTIVE_OPACITY,
    SK_INACTIVITY_SEC,
    SK_FADE_SPEED_MS,
    SK_THEME,
    SK_BG_IMAGE,
    SK_BG_DIM,
    SK_STEP_SLIDER,
    SK_STEP_INPUT,
    SK_CLICK_PULSE,
    SK_ANTI_BOUNCE,
    SK_ANTI_BOUNCE_MS,
    SK_BALL_TOPMOST,
    SK_MAIN_TOPMOST,
    SK_AUTO_FULLSCREEN,
    SK_SNAP_EDGE,
    SK_SNAP_DIST,
    SK_GLOBAL_HOTKEY,
    SK_HOTKEY_COMBO,
    SK_TAP_SOUND,
    SK_CUSTOM_TAP_WAV,
    SK_MILE_50,
    SK_MILE_100,
    SK_CUSTOM_MILE_WAV,
    SK_GOALS_PATH,
    SK_ADD_GOAL,
    SK_DEL_RESET_GOAL,
    SK_GIT_SYNC,
    SK_GIT_INTERVAL,
    SK_LIVE_WATCH,
    SK_PULL_INTERVAL,
    SK_SYNC_NOW
};

struct HitZone {
    RECT rc = {};
    int id = 0;
    int subAction = 0;
    RECT trackRc = {};
};

struct MainWndContext {
    AppState* state = nullptr;
    HWND hwnd = nullptr;
    HWND* ballHwndPtr = nullptr;

    bool inSettings = false;
    SettingsTab settingsTab = SettingsTab::Looks;
    int scrollY = 0;
    int maxScrollY = 0;

    int hoverHitId = HIT_NONE;
    int hoverSubAction = 0;
    int draggingSliderKey = SK_NONE;
    RECT draggingSliderTrack = {};
    float dialPulse = 0.0f;

    HFONT uiFont = nullptr;
    HBRUSH darkEditBrush = nullptr;
    HBRUSH lightEditBrush = nullptr;

    HWND editStep = nullptr;
    HWND editGoalsPath = nullptr;
    HWND editGoalName = nullptr;
    HWND editGoalTarget = nullptr;

    Image* bgImage = nullptr;
    std::wstring loadedBgPath;

    ULONGLONG lastPullTick = 0;
    std::vector<HitZone> hitZones;
};

struct ThemePalette {
    Color bg;
    Color card;
    Color cardHover;
    Color hairline;
    Color border;
    Color text;
    Color muted;
    Color track;
    Color iosGreen;
    COLORREF editBgRef;
    COLORREF editTextRef;
    bool isLight;
};

static Color GdiCol(COLORREF c, BYTE a = 255) {
    return Color(a, GetRValue(c), GetGValue(c), GetBValue(c));
}

static ThemePalette GetPalette(ThemeMode t) {
    switch (t) {
        case ThemeMode::Light:
            return {
                Color(255, 242, 242, 247), Color(255, 255, 255, 255), Color(255, 247, 247, 250),
                Color(22, 60, 60, 67), Color(24, 60, 60, 67),
                Color(255, 17, 17, 20), Color(255, 110, 110, 118),
                Color(255, 229, 229, 234), Color(255, 52, 199, 89),
                RGB(229, 229, 234), RGB(17, 17, 20), true
            };
        case ThemeMode::Midnight:
            return {
                Color(255, 9, 12, 22), Color(255, 20, 25, 42), Color(255, 28, 35, 56),
                Color(26, 255, 255, 255), Color(32, 160, 180, 255),
                Color(255, 245, 247, 252), Color(255, 142, 152, 182),
                Color(255, 36, 44, 68), Color(255, 48, 209, 88),
                RGB(36, 44, 68), RGB(245, 247, 252), false
            };
        case ThemeMode::Amoled:
            return {
                Color(255, 0, 0, 0), Color(255, 20, 20, 23), Color(255, 30, 30, 34),
                Color(28, 255, 255, 255), Color(34, 255, 255, 255),
                Color(255, 248, 248, 250), Color(255, 142, 142, 147),
                Color(255, 44, 44, 46), Color(255, 48, 209, 88),
                RGB(44, 44, 46), RGB(248, 248, 250), false
            };
        case ThemeMode::Dark:
        default:
            return {
                Color(255, 16, 18, 24), Color(255, 28, 30, 38), Color(255, 36, 39, 49),
                Color(24, 255, 255, 255), Color(28, 255, 255, 255),
                Color(255, 245, 246, 250), Color(255, 142, 146, 160),
                Color(255, 46, 49, 60), Color(255, 48, 209, 88),
                RGB(46, 49, 60), RGB(245, 246, 250), false
            };
    }
}

static void ApplyWindowSettings(MainWndContext* ctx) {
    BOOL dark = (ctx->state->settings.theme != ThemeMode::Light) ? TRUE : FALSE;
    DwmSetWindowAttribute(ctx->hwnd, 20, &dark, sizeof(dark));

    HWND zAfter = ctx->state->settings.mainAlwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
    SetWindowPos(ctx->hwnd, zAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void ReloadBgImage(MainWndContext* ctx) {
    const std::wstring& path = ctx->state->settings.bgImagePath;
    if (path == ctx->loadedBgPath) return;
    delete ctx->bgImage;
    ctx->bgImage = nullptr;
    ctx->loadedBgPath = path;
    if (!path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        ctx->bgImage = Image::FromFile(path.c_str());
        if (ctx->bgImage && ctx->bgImage->GetLastStatus() != Ok) {
            delete ctx->bgImage;
            ctx->bgImage = nullptr;
        }
    }
}

static bool PickColor(HWND owner, COLORREF& inOutColor) {
    static COLORREF customColors[16] = {};
    CHOOSECOLORW cc = {};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.rgbResult = inOutColor;
    cc.lpCustColors = customColors;
    cc.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (ChooseColorW(&cc)) {
        inOutColor = cc.rgbResult;
        return true;
    }
    return false;
}

static std::wstring PickFile(HWND owner, const wchar_t* filter) {
    wchar_t buf[MAX_PATH] = {};
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_FILEMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        return buf;
    }
    return L"";
}

static void AddRoundRectPath(GraphicsPath& path, const RectF& rc, float radius) {
    float d = std::min(radius * 2.0f, std::min(rc.Width, rc.Height));
    if (d <= 0.5f) {
        path.AddRectangle(rc);
        return;
    }
    path.AddArc(rc.X, rc.Y, d, d, 180, 90);
    path.AddArc(rc.X + rc.Width - d, rc.Y, d, d, 270, 90);
    path.AddArc(rc.X + rc.Width - d, rc.Y + rc.Height - d, d, d, 0, 90);
    path.AddArc(rc.X, rc.Y + rc.Height - d, d, d, 90, 90);
    path.CloseFigure();
}

static void FillRoundRect(Graphics& g, const RectF& rc, float radius, Color fill, Color border = Color(0, 0, 0, 0)) {
    GraphicsPath path;
    AddRoundRectPath(path, rc, radius);
    SolidBrush br(fill);
    g.FillPath(&br, &path);
    if (border.GetAlpha() > 0) {
        Pen pen(border, 1.0f);
        g.DrawPath(&pen, &path);
    }
}

static void DrawPillButton(Graphics& g, Font& font, const RectF& rc, const std::wstring& text,
                           Color bg, Color fg, Color border, float radius = 10.0f) {
    FillRoundRect(g, rc, radius, bg, border);
    StringFormat fmt;
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush fgBr(fg);
    g.DrawString(text.c_str(), -1, &font, rc, &fmt, &fgBr);
}

static void DrawGearVector(Graphics& g, float cx, float cy, float r, Color col) {
    Pen pen(col, 1.8f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawEllipse(&pen, cx - r * 0.42f, cy - r * 0.42f, r * 0.84f, r * 0.84f);
    for (int i = 0; i < 8; ++i) {
        double a = i * (3.1415926535 / 4.0);
        float x1 = cx + (float)(std::cos(a) * r * 0.62);
        float y1 = cy + (float)(std::sin(a) * r * 0.62);
        float x2 = cx + (float)(std::cos(a) * r * 0.92);
        float y2 = cy + (float)(std::sin(a) * r * 0.92);
        g.DrawLine(&pen, x1, y1, x2, y2);
    }
}

static void DrawToggleSwitch(Graphics& g, float x, float y, bool on, Color onColor, Color trackOff) {
    float w = 44.0f, h = 24.0f;
    RectF tr(x, y, w, h);
    FillRoundRect(g, tr, h * 0.5f, on ? onColor : trackOff);
    float thumbD = 18.0f;
    float tx = on ? (x + w - thumbD - 3.0f) : (x + 3.0f);
    SolidBrush thumbSh(Color(45, 0, 0, 0));
    g.FillEllipse(&thumbSh, tx, y + 4.0f, thumbD, thumbD);
    SolidBrush thumbBr(Color(255, 255, 255, 255));
    g.FillEllipse(&thumbBr, tx, y + 3.0f, thumbD, thumbD);
}

struct SettingSpec {
    RowKind kind;
    int key;
    std::wstring label;
    int minVal = 0;
    int maxVal = 100;
};

static std::vector<SettingSpec> GetSettingsForTab(SettingsTab tab) {
    switch (tab) {
        case SettingsTab::Looks:
            return {
                {RowKind::Section, 0, L"BALL & RING"},
                {RowKind::Color, SK_BALL_COLOR, L"Ball Fill Color"},
                {RowKind::Color, SK_RING_COLOR, L"Ring (\"Lenta\") Color"},
                {RowKind::Color, SK_GRAD_COLOR, L"Gradient End Color"},
                {RowKind::Color, SK_TEXT_COLOR, L"Text Color"},
                {RowKind::Choice, SK_RING_STYLE, L"Ring Style"},
                {RowKind::Slider, SK_RING_THICKNESS, L"Ring Thickness (0 = Auto)", 0, 20},
                {RowKind::Slider, SK_BALL_SIZE, L"Floating Ball Size", 52, 280},
                {RowKind::Toggle, SK_GLASS_EFFECT, L"Glass Sheen & Specular Rim"},
                {RowKind::Toggle, SK_BALL_SHADOW, L"Ambient Drop Shadow"},

                {RowKind::Section, 0, L"TYPOGRAPHY"},
                {RowKind::Choice, SK_TEXT_LAYOUT, L"Text Layout"},
                {RowKind::Slider, SK_TEXT_SCALE, L"Text Scale", 60, 150},

                {RowKind::Section, 0, L"OPACITY & FADE TIMER"},
                {RowKind::Slider, SK_ACTIVE_OPACITY, L"Active Opacity", 40, 255},
                {RowKind::Toggle, SK_INACTIVITY_FADE, L"Lower Opacity When Idle"},
                {RowKind::Slider, SK_INACTIVE_OPACITY, L"Idle Opacity", 15, 255},
                {RowKind::Slider, SK_INACTIVITY_SEC, L"Inactivity Timer", 1, 60},
                {RowKind::Slider, SK_FADE_SPEED_MS, L"Fade Transition Speed", 80, 1500},

                {RowKind::Section, 0, L"APP THEME & BACKGROUND"},
                {RowKind::Choice, SK_THEME, L"App Theme"},
                {RowKind::ButtonPair, SK_BG_IMAGE, L"Background Image"},
                {RowKind::Slider, SK_BG_DIM, L"Background Dimming", 0, 245}
            };
        case SettingsTab::Behavior:
            return {
                {RowKind::Section, 0, L"COUNTING & FEEDBACK"},
                {RowKind::Slider, SK_STEP_SLIDER, L"Step Size (Quick Slider)", 1, 100},
                {RowKind::StepInput, SK_STEP_INPUT, L"Exact Custom Step"},
                {RowKind::Toggle, SK_CLICK_PULSE, L"Click Pulse Halo Animation"},
                {RowKind::Toggle, SK_ANTI_BOUNCE, L"Anti-Bounce (Debounce Taps)"},
                {RowKind::Slider, SK_ANTI_BOUNCE_MS, L"Anti-Bounce Window", 50, 1000},

                {RowKind::Section, 0, L"WINDOW & SNAPPING"},
                {RowKind::Toggle, SK_BALL_TOPMOST, L"Floating Ball Always on Top"},
                {RowKind::Toggle, SK_MAIN_TOPMOST, L"Main Window Always on Top"},
                {RowKind::Toggle, SK_AUTO_FULLSCREEN, L"Auto-Hide Ball in Fullscreen"},
                {RowKind::Toggle, SK_SNAP_EDGE, L"Snap Ball to Screen Edges"},
                {RowKind::Slider, SK_SNAP_DIST, L"Snap Distance", 6, 40},

                {RowKind::Section, 0, L"GLOBAL HOTKEY"},
                {RowKind::Toggle, SK_GLOBAL_HOTKEY, L"Enable Global Increment Hotkey"},
                {RowKind::Choice, SK_HOTKEY_COMBO, L"Global Hotkey Combo"}
            };
        case SettingsTab::Sounds:
            return {
                {RowKind::Section, 0, L"TAP SOUND"},
                {RowKind::Choice, SK_TAP_SOUND, L"Tap Sound Preset"},
                {RowKind::ButtonPair, SK_CUSTOM_TAP_WAV, L"Custom Tap .wav"},

                {RowKind::Section, 0, L"MILESTONE CHIMES"},
                {RowKind::Toggle, SK_MILE_50, L"Chime Every 50 Counts"},
                {RowKind::Toggle, SK_MILE_100, L"Chime Every 100 Counts"},
                {RowKind::ButtonPair, SK_CUSTOM_MILE_WAV, L"Custom Milestone .wav"}
            };
        case SettingsTab::Storage:
        default:
            return {
                {RowKind::Section, 0, L"PLAIN-TEXT GOALS (.TXT)"},
                {RowKind::PathBox, SK_GOALS_PATH, L"Goals File Path"},
                {RowKind::GoalAdder, SK_ADD_GOAL, L"Add Goal (Name / Target)"},
                {RowKind::ButtonPair, SK_DEL_RESET_GOAL, L"Goal & Daily Actions"},

                {RowKind::Section, 0, L"PRIVATE GIT SYNC"},
                {RowKind::Toggle, SK_GIT_SYNC, L"Enable Git Sync (Debounced Push)"},
                {RowKind::Slider, SK_GIT_INTERVAL, L"Push Debounce Timer", 5, 300},
                {RowKind::Toggle, SK_LIVE_WATCH, L"Live Watch .txt & Auto-Pull"},
                {RowKind::Slider, SK_PULL_INTERVAL, L"Auto-Pull Timer", 10, 600},
                {RowKind::ButtonPair, SK_SYNC_NOW, L"Manual Sync"}
            };
    }
}

static int GetRowHeight(const SettingSpec& sp) {
    if (sp.kind == RowKind::Section) return 32;
    if (sp.kind == RowKind::Slider) return 58;
    if (sp.kind == RowKind::GoalAdder || sp.kind == RowKind::PathBox) return 78;
    return 46;
}

static int GetSliderValue(const AppSettings& s, int key) {
    switch (key) {
        case SK_RING_THICKNESS: return s.ringThickness;
        case SK_BALL_SIZE: return s.ballSize;
        case SK_TEXT_SCALE: return s.textScalePct;
        case SK_ACTIVE_OPACITY: return s.activeOpacity;
        case SK_INACTIVE_OPACITY: return s.inactiveOpacity;
        case SK_INACTIVITY_SEC: return s.inactivitySeconds;
        case SK_FADE_SPEED_MS: return s.fadeSpeedMs;
        case SK_BG_DIM: return s.bgDimOpacity;
        case SK_STEP_SLIDER: return std::clamp(s.stepSize, 1, 100);
        case SK_ANTI_BOUNCE_MS: return s.antiBounceMs;
        case SK_SNAP_DIST: return s.snapDistance;
        case SK_GIT_INTERVAL: return s.gitSyncIntervalSec;
        case SK_PULL_INTERVAL: return s.livePullIntervalSec;
        default: return 0;
    }
}

static void SetSliderValue(MainWndContext* ctx, int key, int val) {
    auto& s = ctx->state->settings;
    switch (key) {
        case SK_RING_THICKNESS: s.ringThickness = val; break;
        case SK_BALL_SIZE: s.ballSize = val; break;
        case SK_TEXT_SCALE: s.textScalePct = val; break;
        case SK_ACTIVE_OPACITY: s.activeOpacity = val; break;
        case SK_INACTIVE_OPACITY: s.inactiveOpacity = val; break;
        case SK_INACTIVITY_SEC: s.inactivitySeconds = val; break;
        case SK_FADE_SPEED_MS: s.fadeSpeedMs = val; break;
        case SK_BG_DIM: s.bgDimOpacity = val; break;
        case SK_STEP_SLIDER:
            s.stepSize = val;
            SetWindowTextW(ctx->editStep, std::to_wstring(val).c_str());
            break;
        case SK_ANTI_BOUNCE_MS: s.antiBounceMs = val; break;
        case SK_SNAP_DIST: s.snapDistance = val; break;
        case SK_GIT_INTERVAL: s.gitSyncIntervalSec = val; break;
        case SK_PULL_INTERVAL: s.livePullIntervalSec = val; break;
    }
}

static std::wstring FormatSliderBadge(int key, int val) {
    switch (key) {
        case SK_RING_THICKNESS: return (val == 0) ? L"Auto" : (std::to_wstring(val) + L" px");
        case SK_BALL_SIZE:
        case SK_SNAP_DIST: return std::to_wstring(val) + L" px";
        case SK_TEXT_SCALE: return std::to_wstring(val) + L"%";
        case SK_ACTIVE_OPACITY:
        case SK_INACTIVE_OPACITY:
        case SK_BG_DIM:
            return std::to_wstring((int)std::round((val / 255.0) * 100.0)) + L"%";
        case SK_INACTIVITY_SEC:
        case SK_GIT_INTERVAL:
        case SK_PULL_INTERVAL:
            return std::to_wstring(val) + L"s";
        case SK_FADE_SPEED_MS:
        case SK_ANTI_BOUNCE_MS:
            return std::to_wstring(val) + L"ms";
        case SK_STEP_SLIDER:
            return L"+" + std::to_wstring(val);
        default:
            return std::to_wstring(val);
    }
}

static bool GetToggleValue(const AppSettings& s, int key) {
    switch (key) {
        case SK_GLASS_EFFECT: return s.ballGlassEffect;
        case SK_BALL_SHADOW: return s.ballShadow;
        case SK_INACTIVITY_FADE: return s.inactivityFade;
        case SK_CLICK_PULSE: return s.clickPulseAnim;
        case SK_ANTI_BOUNCE: return s.antiBounce;
        case SK_BALL_TOPMOST: return s.ballAlwaysOnTop;
        case SK_MAIN_TOPMOST: return s.mainAlwaysOnTop;
        case SK_AUTO_FULLSCREEN: return s.autoHideFullscreen;
        case SK_SNAP_EDGE: return s.snapToEdge;
        case SK_GLOBAL_HOTKEY: return s.globalHotkeyEnabled;
        case SK_MILE_50: return s.milestone50;
        case SK_MILE_100: return s.milestone100;
        case SK_GIT_SYNC: return s.gitSyncEnabled;
        case SK_LIVE_WATCH: return s.liveWatchEnabled;
        default: return false;
    }
}

static std::wstring GetChoiceLabel(const AppSettings& s, int key) {
    switch (key) {
        case SK_RING_STYLE: {
            const wchar_t* names[] = {L"Solid", L"Glow", L"Segmented", L"Thin", L"Gradient"};
            return names[(int)s.ringStyle % 5];
        }
        case SK_TEXT_LAYOUT: {
            const wchar_t* names[] = {L"Count + %", L"% + Count", L"Count Only", L"% Only", L"Count + Meta"};
            return names[(int)s.textLayout % 5];
        }
        case SK_THEME: {
            const wchar_t* names[] = {L"Dark", L"Light", L"Midnight", L"AMOLED"};
            return names[(int)s.theme % 4];
        }
        case SK_HOTKEY_COMBO: {
            if (s.hotkeyVk == VK_SPACE && s.hotkeyModifiers == (MOD_CONTROL | MOD_ALT)) return L"Ctrl + Alt + Space";
            if (s.hotkeyVk == VK_SPACE && s.hotkeyModifiers == (MOD_CONTROL | MOD_SHIFT)) return L"Ctrl + Shift + Space";
            if (s.hotkeyVk == VK_F8) return L"F8";
            if (s.hotkeyVk == VK_F9) return L"F9";
            if (s.hotkeyVk == VK_F10) return L"F10";
            return L"Ctrl + Alt + Space";
        }
        case SK_TAP_SOUND: {
            const wchar_t* names[] = {L"Off", L"Soft Tick", L"Wood Click", L"Crystal Pop", L"Beep", L"Custom .wav"};
            return names[(int)s.tapSound % 6];
        }
        default: return L"";
    }
}

static COLORREF* GetColorPtr(AppSettings& s, int key) {
    switch (key) {
        case SK_BALL_COLOR: return &s.ballColor;
        case SK_RING_COLOR: return &s.ringColor;
        case SK_GRAD_COLOR: return &s.gradientEndColor;
        case SK_TEXT_COLOR: return &s.textColor;
        default: return nullptr;
    }
}

static void HideEdit(HWND h) {
    if (h && IsWindowVisible(h)) ShowWindow(h, SW_HIDE);
}

static void PositionEditIfChanged(HWND parent, HWND h, int x, int y, int w, int hgt) {
    if (!h) return;
    RECT cur = {};
    GetWindowRect(h, &cur);
    POINT tl = {cur.left, cur.top};
    ScreenToClient(parent, &tl);
    int curW = cur.right - cur.left;
    int curH = cur.bottom - cur.top;
    if (tl.x != x || tl.y != y || curW != w || curH != hgt) {
        MoveWindow(h, x, y, w, hgt, TRUE);
    }
    if (!IsWindowVisible(h)) {
        ShowWindow(h, SW_SHOWNOACTIVATE);
    }
}

static void HideAllEditControls(MainWndContext* ctx) {
    HideEdit(ctx->editStep);
    HideEdit(ctx->editGoalsPath);
    HideEdit(ctx->editGoalName);
    HideEdit(ctx->editGoalTarget);
}

static void AddHit(MainWndContext* ctx, const RECT& rc, int id, int sub = 0, const RECT& track = {}) {
    ctx->hitZones.push_back({rc, id, sub, track});
}

static void PaintMainWindow(MainWndContext* ctx, HDC hdc, const RECT& clientRc) {
    int w = clientRc.right - clientRc.left;
    int h = clientRc.bottom - clientRc.top;
    if (w <= 0 || h <= 0) return;

    ctx->hitZones.clear();
    const auto& s = ctx->state->settings;
    ThemePalette pal = GetPalette(s.theme);
    Color accentCol(255, 0, 122, 255);

    HDC memDc = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDc, memBmp);

    Graphics g(memDc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

    if (s.theme == ThemeMode::Amoled) {
        g.Clear(pal.bg);
    } else {
        Color bgTop(255,
                    (BYTE)std::min(255, (int)pal.bg.GetR() + 6),
                    (BYTE)std::min(255, (int)pal.bg.GetG() + 6),
                    (BYTE)std::min(255, (int)pal.bg.GetB() + 6));
        LinearGradientBrush bgGradient(PointF(0.0f, 0.0f), PointF(0.0f, (float)h), bgTop, pal.bg);
        g.FillRectangle(&bgGradient, 0.0f, 0.0f, (float)w, (float)h);
    }

    ReloadBgImage(ctx);
    if (ctx->bgImage && !ctx->inSettings) {
        g.DrawImage(ctx->bgImage, 0, 0, w, h);
        SolidBrush scrim(Color((BYTE)s.bgDimOpacity, pal.bg.GetR(), pal.bg.GetG(), pal.bg.GetB()));
        g.FillRectangle(&scrim, 0, 0, w, h);
    }

    FontFamily ff(L"Segoe UI");
    Font titleFont(&ff, 15.5f, FontStyleBold, UnitPixel);
    Font subBoldFont(&ff, 12.5f, FontStyleBold, UnitPixel);
    Font bodyFont(&ff, 13.5f, FontStyleRegular, UnitPixel);
    Font smallFont(&ff, 11.5f, FontStyleRegular, UnitPixel);
    Font bigCountFont(&ff, 48.0f, FontStyleBold, UnitPixel);
    Font pctFont(&ff, 15.0f, FontStyleRegular, UnitPixel);

    // --- Header Bar ---
    RectF gearRc(18.0f, 16.0f, 36.0f, 34.0f);
    bool gearHover = (ctx->hoverHitId == HIT_GEAR);
    FillRoundRect(g, gearRc, 17.0f,
                  ctx->inSettings ? accentCol : (gearHover ? pal.cardHover : pal.card));
    if (ctx->inSettings) {
        StringFormat af;
        af.SetAlignment(StringAlignmentCenter);
        af.SetLineAlignment(StringAlignmentCenter);
        SolidBrush wb(Color(255, 255, 255, 255));
        g.DrawString(L"\x2190", -1, &titleFont, gearRc, &af, &wb);
    } else {
        DrawGearVector(g, 36.0f, 33.0f, 7.8f, pal.text);
    }
    AddHit(ctx, {18, 16, 54, 50}, HIT_GEAR);

    if (!ctx->inSettings) {
        HideAllEditControls(ctx);

        // iOS Segmented Control: Daily | Goal
        RectF segBg((float)(w / 2 - 88), 16.0f, 176.0f, 34.0f);
        FillRoundRect(g, segBg, 17.0f, pal.card);

        bool isDaily = (s.mode == CounterMode::Daily);
        RectF dailyRc(segBg.X + 3.0f, segBg.Y + 3.0f, 84.0f, 28.0f);
        RectF goalRc(segBg.X + 89.0f, segBg.Y + 3.0f, 84.0f, 28.0f);

        DrawPillButton(g, subBoldFont, dailyRc, L"Daily",
                       isDaily ? accentCol : Color(0, 0, 0, 0),
                       isDaily ? Color(255, 255, 255, 255) : pal.muted, Color(0, 0, 0, 0), 14.0f);
        DrawPillButton(g, subBoldFont, goalRc, L"Goal",
                       !isDaily ? accentCol : Color(0, 0, 0, 0),
                       !isDaily ? Color(255, 255, 255, 255) : pal.muted, Color(0, 0, 0, 0), 14.0f);
        AddHit(ctx, {(LONG)dailyRc.X, (LONG)dailyRc.Y, (LONG)(dailyRc.X + dailyRc.Width), (LONG)(dailyRc.Y + dailyRc.Height)}, HIT_TAB_DAILY);
        AddHit(ctx, {(LONG)goalRc.X, (LONG)goalRc.Y, (LONG)(goalRc.X + goalRc.Width), (LONG)(goalRc.Y + goalRc.Height)}, HIT_TAB_GOAL);

        // Ball Pill
        RectF ballBtnRc((float)(w - 84), 16.0f, 66.0f, 34.0f);
        bool ballHover = (ctx->hoverHitId == HIT_BALL_TOGGLE);
        FillRoundRect(g, ballBtnRc, 17.0f, ballHover ? pal.cardHover : pal.card);
        SolidBrush dotBr(s.ballVisible ? pal.iosGreen : pal.muted);
        g.FillEllipse(&dotBr, ballBtnRc.X + 14.0f, ballBtnRc.Y + 13.0f, 8.0f, 8.0f);
        StringFormat bFmt;
        bFmt.SetAlignment(StringAlignmentNear);
        bFmt.SetLineAlignment(StringAlignmentCenter);
        SolidBrush btBr(pal.text);
        g.DrawString(L"Ball", -1, &subBoldFont, RectF(ballBtnRc.X + 29.0f, ballBtnRc.Y, 32.0f, 34.0f), &bFmt, &btBr);
        AddHit(ctx, {(LONG)ballBtnRc.X, (LONG)ballBtnRc.Y, (LONG)(ballBtnRc.X + ballBtnRc.Width), (LONG)(ballBtnRc.Y + ballBtnRc.Height)}, HIT_BALL_TOGGLE);

        // Goal Card
        if (!isDaily && !ctx->state->goals.empty()) {
            int gidx = std::clamp(s.activeGoalIndex, 0, (int)ctx->state->goals.size() - 1);
            const auto& goal = ctx->state->goals[gidx];

            RectF gCard(26.0f, 68.0f, (float)(w - 52), 48.0f);
            FillRoundRect(g, gCard, 14.0f, pal.card);

            RectF prevRc(gCard.X + 8.0f, gCard.Y + 8.0f, 32.0f, 32.0f);
            RectF nextRc(gCard.X + gCard.Width - 40.0f, gCard.Y + 8.0f, 32.0f, 32.0f);
            DrawPillButton(g, subBoldFont, prevRc, L"\x2039",
                           ctx->hoverHitId == HIT_GOAL_PREV ? pal.track : Color(0, 0, 0, 0),
                           pal.text, Color(0, 0, 0, 0), 16.0f);
            DrawPillButton(g, subBoldFont, nextRc, L"\x203A",
                           ctx->hoverHitId == HIT_GOAL_NEXT ? pal.track : Color(0, 0, 0, 0),
                           pal.text, Color(0, 0, 0, 0), 16.0f);
            AddHit(ctx, {(LONG)prevRc.X, (LONG)prevRc.Y, (LONG)(prevRc.X + prevRc.Width), (LONG)(prevRc.Y + prevRc.Height)}, HIT_GOAL_PREV);
            AddHit(ctx, {(LONG)nextRc.X, (LONG)nextRc.Y, (LONG)(nextRc.X + nextRc.Width), (LONG)(nextRc.Y + nextRc.Height)}, HIT_GOAL_NEXT);

            StringFormat cFmt;
            cFmt.SetAlignment(StringAlignmentCenter);
            cFmt.SetLineAlignment(StringAlignmentCenter);
            SolidBrush tBr(pal.text);
            SolidBrush mBr(pal.muted);
            g.DrawString(TruncateText(goal.name, 26).c_str(), -1, &titleFont,
                         RectF(gCard.X + 46.0f, gCard.Y + 5.0f, gCard.Width - 92.0f, 22.0f), &cFmt, &tBr);
            std::wstring sub = FormatNumber(goal.count) + L" / " + FormatNumber(goal.target);
            g.DrawString(sub.c_str(), -1, &smallFont,
                         RectF(gCard.X + 46.0f, gCard.Y + 26.0f, gCard.Width - 92.0f, 18.0f), &cFmt, &mBr);
        }

        // --- Apple Fitness Style Center Dial ---
        float circleD = 256.0f;
        float cx = w * 0.5f;
        float cy = 266.0f;
        RectF circleRc(cx - circleD * 0.5f, cy - circleD * 0.5f, circleD, circleD);
        AddHit(ctx, {(LONG)circleRc.X, (LONG)circleRc.Y, (LONG)(circleRc.X + circleRc.Width), (LONG)(circleRc.Y + circleRc.Height)}, HIT_BIG_CIRCLE);

        int cycles = 0;
        double ratio = GetCurrentProgressRatio(*ctx->state, cycles);
        COLORREF activeRing = isDaily ? GetCycleRingColor(s.ringColor, cycles) : s.ringColor;

        float haloPad = 22.0f + ctx->dialPulse * 14.0f;
        BYTE haloAlpha = (BYTE)std::clamp(18 + (ctx->hoverHitId == HIT_BIG_CIRCLE ? 14 : 0) + (int)(ctx->dialPulse * 48.0f), 0, 85);
        SolidBrush haloBr(GdiCol(activeRing, haloAlpha));
        g.FillEllipse(&haloBr, circleRc.X - haloPad * 0.5f, circleRc.Y - haloPad * 0.5f,
                      circleD + haloPad, circleD + haloPad);

        LinearGradientBrush dialGrad(
            PointF(circleRc.X, circleRc.Y),
            PointF(circleRc.X + circleD, circleRc.Y + circleD),
            GdiCol(s.ballColor, 248),
            Color(252,
                  (BYTE)std::max(0, (int)GetRValue(s.ballColor) - 12),
                  (BYTE)std::max(0, (int)GetGValue(s.ballColor) - 12),
                  (BYTE)std::max(0, (int)GetBValue(s.ballColor) - 12))
        );
        g.FillEllipse(&dialGrad, circleRc);

        if (s.ballGlassEffect) {
            Pen rimPen(Color(45, 255, 255, 255), 1.25f);
            g.DrawEllipse(&rimPen, circleRc.X + 1.0f, circleRc.Y + 1.0f, circleD - 2.0f, circleD - 2.0f);
        }

        float ringW = 14.0f;
        float inset = ringW * 0.5f + 7.0f;
        RectF ringRc(circleRc.X + inset, circleRc.Y + inset, circleD - inset * 2.0f, circleD - inset * 2.0f);

        Pen trackPen(Color(36, 255, 255, 255), ringW);
        g.DrawEllipse(&trackPen, ringRc);

        if (ratio > 0.001) {
            float sweep = (float)(ratio * 360.0);
            if (s.ringStyle == RingStyle::Glow || s.ringStyle == RingStyle::Gradient) {
                Pen glowPen(GdiCol(activeRing, 60), ringW * 1.8f);
                glowPen.SetStartCap(LineCapRound);
                glowPen.SetEndCap(LineCapRound);
                g.DrawArc(&glowPen, ringRc, -90.0f, sweep);
            }
            if (s.ringStyle == RingStyle::Segmented) {
                const int segs = 30;
                int lit = (int)std::round(ratio * segs);
                Pen segPen(GdiCol(activeRing, 255), ringW);
                segPen.SetStartCap(LineCapRound);
                segPen.SetEndCap(LineCapRound);
                for (int i = 0; i < lit; ++i) {
                    g.DrawArc(&segPen, ringRc, -90.0f + i * (360.0f / segs), (360.0f / segs) * 0.62f);
                }
            } else if (s.ringStyle == RingStyle::Gradient) {
                LinearGradientBrush gradBr(
                    PointF(ringRc.X, ringRc.Y),
                    PointF(ringRc.X + ringRc.Width, ringRc.Y + ringRc.Height),
                    GdiCol(activeRing, 255),
                    GdiCol(s.gradientEndColor, 255)
                );
                Pen gradPen(&gradBr, ringW);
                gradPen.SetStartCap(LineCapRound);
                gradPen.SetEndCap(LineCapRound);
                g.DrawArc(&gradPen, ringRc, -90.0f, sweep);
            } else {
                Pen ringPen(GdiCol(activeRing, 255), s.ringStyle == RingStyle::Thin ? 6.5f : ringW);
                ringPen.SetStartCap(LineCapRound);
                ringPen.SetEndCap(LineCapRound);
                g.DrawArc(&ringPen, ringRc, -90.0f, sweep);
            }
        }

        long long count = GetCurrentCount(*ctx->state);
        int pctInt = (int)std::round(ratio * 100.0);
        std::wstring countStr = FormatNumber(count);
        std::wstring pctStr = std::to_wstring(pctInt) + L"%";
        if (isDaily && cycles > 0) {
            pctStr += L"  \x00B7  " + std::to_wstring(cycles) + L" cycle" + (cycles > 1 ? L"s" : L"");
        } else if (!isDaily) {
            pctStr += L" complete";
        }

        StringFormat cFmt;
        cFmt.SetAlignment(StringAlignmentCenter);
        cFmt.SetLineAlignment(StringAlignmentCenter);
        SolidBrush cTextBr(GdiCol(s.textColor));
        SolidBrush cSubBr(GdiCol(s.textColor, 185));

        g.DrawString(countStr.c_str(), -1, &bigCountFont,
                     RectF(circleRc.X + 20.0f, cy - 38.0f, circleD - 40.0f, 54.0f), &cFmt, &cTextBr);
        g.DrawString(pctStr.c_str(), -1, &pctFont,
                     RectF(circleRc.X + 20.0f, cy + 22.0f, circleD - 40.0f, 26.0f), &cFmt, &cSubBr);

        // Quick Step Pills
        const int steps[] = {1, 5, 10, 50, 100};
        const int hitIds[] = {HIT_STEP_1, HIT_STEP_5, HIT_STEP_10, HIT_STEP_50, HIT_STEP_100};
        float pillW = 60.0f, gap = 8.0f;
        float startX = (w - (5 * pillW + 4 * gap)) * 0.5f;
        float stepY = 426.0f;

        for (int i = 0; i < 5; ++i) {
            RectF prc(startX + i * (pillW + gap), stepY, pillW, 34.0f);
            bool active = (s.stepSize == steps[i]);
            bool hov = (ctx->hoverHitId == hitIds[i]);
            DrawPillButton(g, subBoldFont, prc, L"+" + std::to_wstring(steps[i]),
                           active ? accentCol : (hov ? pal.cardHover : pal.card),
                           active ? Color(255, 255, 255, 255) : pal.text,
                           Color(0, 0, 0, 0), 17.0f);
            AddHit(ctx, {(LONG)prc.X, (LONG)prc.Y, (LONG)(prc.X + prc.Width), (LONG)(prc.Y + prc.Height)}, hitIds[i]);
        }

        float btnY = 474.0f;
        if (isDaily) {
            RectF decRc((float)(w / 2 - 122), btnY, 114.0f, 36.0f);
            RectF rstRc((float)(w / 2 + 8), btnY, 114.0f, 36.0f);
            DrawPillButton(g, subBoldFont, decRc, L"-" + std::to_wstring(s.stepSize),
                           ctx->hoverHitId == HIT_DEC_BTN ? pal.cardHover : pal.card, pal.text, Color(0, 0, 0, 0), 18.0f);
            DrawPillButton(g, subBoldFont, rstRc, L"Reset Daily",
                           ctx->hoverHitId == HIT_RESET_DAILY ? Color(45, 255, 69, 58) : pal.card,
                           Color(255, 255, 69, 58), Color(0, 0, 0, 0), 18.0f);
            AddHit(ctx, {(LONG)decRc.X, (LONG)decRc.Y, (LONG)(decRc.X + decRc.Width), (LONG)(decRc.Y + decRc.Height)}, HIT_DEC_BTN);
            AddHit(ctx, {(LONG)rstRc.X, (LONG)rstRc.Y, (LONG)(rstRc.X + rstRc.Width), (LONG)(rstRc.Y + rstRc.Height)}, HIT_RESET_DAILY);
        } else {
            RectF decRc((float)(w / 2 - 64), btnY, 128.0f, 36.0f);
            DrawPillButton(g, subBoldFont, decRc, L"-" + std::to_wstring(s.stepSize),
                           ctx->hoverHitId == HIT_DEC_BTN ? pal.cardHover : pal.card, pal.text, Color(0, 0, 0, 0), 18.0f);
            AddHit(ctx, {(LONG)decRc.X, (LONG)decRc.Y, (LONG)(decRc.X + decRc.Width), (LONG)(decRc.Y + decRc.Height)}, HIT_DEC_BTN);
        }

        StringFormat hintFmt;
        hintFmt.SetAlignment(StringAlignmentCenter);
        SolidBrush mBr(pal.muted);
        std::wstring footer = L"Space / Enter to count   \x00B7   ";
        footer += s.gitSyncEnabled ? (L"Git: " + ctx->state->syncStatus) : L"Local .txt";
        g.DrawString(footer.c_str(), -1, &smallFont, RectF(16.0f, (float)(h - 32), (float)(w - 32), 20.0f), &hintFmt, &mBr);
    } else {
        // --- iOS GROUPED SETTINGS VIEW ---
        SolidBrush tBr(pal.text);
        StringFormat lFmt;
        lFmt.SetAlignment(StringAlignmentNear);
        lFmt.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(L"Settings", -1, &titleFont, RectF(66.0f, 16.0f, 180.0f, 34.0f), &lFmt, &tBr);

        // Segmented Category Bar
        const wchar_t* tabNames[] = {L"Looks", L"Behavior", L"Sounds", L"Sync"};
        const int tabIds[] = {HIT_STAB_LOOKS, HIT_STAB_BEHAVIOR, HIT_STAB_SOUNDS, HIT_STAB_STORAGE};
        RectF tabBar(20.0f, 62.0f, (float)(w - 40), 34.0f);
        FillRoundRect(g, tabBar, 12.0f, pal.card);
        float tw = (tabBar.Width - 10.0f) / 4.0f;
        for (int i = 0; i < 4; ++i) {
            RectF trc(tabBar.X + 4.0f + i * (tw + 0.6f), tabBar.Y + 3.0f, tw, 28.0f);
            bool active = ((int)ctx->settingsTab == i);
            DrawPillButton(g, subBoldFont, trc, tabNames[i],
                           active ? accentCol : Color(0, 0, 0, 0),
                           active ? Color(255, 255, 255, 255) : pal.muted,
                           Color(0, 0, 0, 0), 9.0f);
            AddHit(ctx, {(LONG)trc.X, (LONG)trc.Y, (LONG)(trc.X + trc.Width), (LONG)(trc.Y + trc.Height)}, tabIds[i]);
        }

        const int viewTop = 108;
        const int viewBottom = h - 12;
        auto specs = GetSettingsForTab(ctx->settingsTab);

        int contentH = 12;
        for (const auto& sp : specs) contentH += GetRowHeight(sp);
        ctx->maxScrollY = std::max(0, contentH - (viewBottom - viewTop));
        ctx->scrollY = std::clamp(ctx->scrollY, 0, ctx->maxScrollY);

        Region clipReg(Rect(0, viewTop, w, viewBottom - viewTop));
        g.SetClip(&clipReg);

        bool showedStep = false, showedPath = false, showedGoalAdder = false;

        int curY = viewTop + 4 - ctx->scrollY;
        const float cardX = 20.0f;
        const float cardW = (float)(w - 40);

        // Precompute grouped card blocks between Section headers
        size_t idx = 0;
        while (idx < specs.size()) {
            if (specs[idx].kind == RowKind::Section) {
                int rh = GetRowHeight(specs[idx]);
                if (curY + rh >= viewTop && curY <= viewBottom) {
                    SolidBrush secBr(pal.muted);
                    Font secFont(&ff, 11.0f, FontStyleBold, UnitPixel);
                    g.DrawString(specs[idx].label.c_str(), -1, &secFont,
                                 RectF(cardX + 12.0f, (float)curY + 8.0f, cardW - 24.0f, 20.0f), &lFmt, &secBr);
                }
                curY += rh;
                idx++;
                continue;
            }

            // Collect contiguous non-section rows into one grouped iOS card
            size_t endIdx = idx;
            int groupH = 0;
            while (endIdx < specs.size() && specs[endIdx].kind != RowKind::Section) {
                groupH += GetRowHeight(specs[endIdx]);
                endIdx++;
            }

            if (curY + groupH >= viewTop && curY <= viewBottom) {
                FillRoundRect(g, RectF(cardX, (float)curY, cardW, (float)groupH), 14.0f, pal.card);
            }

            int rowY = curY;
            for (size_t j = idx; j < endIdx; ++j) {
                const auto& sp = specs[j];
                int rowH = GetRowHeight(sp);
                int hitId = HIT_SETTINGS_ROW_BASE + sp.key;
                bool visible = (rowY + rowH >= viewTop && rowY <= viewBottom);

                if (visible) {
                    // Subtle hover highlight inside card
                    if (ctx->hoverHitId == hitId && sp.kind != RowKind::PathBox && sp.kind != RowKind::GoalAdder) {
                        FillRoundRect(g, RectF(cardX + 2.0f, (float)rowY + 2.0f, cardW - 4.0f, (float)rowH - 4.0f), 10.0f, pal.cardHover);
                    }

                    // Hairline divider between rows
                    if (j + 1 < endIdx) {
                        Pen hair(pal.hairline, 1.0f);
                        g.DrawLine(&hair, cardX + 16.0f, (float)(rowY + rowH), cardX + cardW - 16.0f, (float)(rowY + rowH));
                    }

                    if (sp.kind == RowKind::Toggle) {
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY, cardW - 80.0f, (float)rowH), &lFmt, &tBr);
                        bool on = GetToggleValue(s, sp.key);
                        DrawToggleSwitch(g, cardX + cardW - 60.0f, (float)rowY + (rowH - 24.0f) * 0.5f, on, pal.iosGreen, pal.track);
                        if (rowY >= viewTop && rowY + rowH <= viewBottom) {
                            AddHit(ctx, {(LONG)cardX, (LONG)rowY, (LONG)(cardX + cardW), (LONG)(rowY + rowH)}, hitId);
                        }
                    } else if (sp.kind == RowKind::Color) {
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY, cardW - 140.0f, (float)rowH), &lFmt, &tBr);
                        COLORREF* cPtr = GetColorPtr(ctx->state->settings, sp.key);
                        COLORREF colVal = cPtr ? *cPtr : RGB(255, 255, 255);

                        StringFormat rFmt;
                        rFmt.SetAlignment(StringAlignmentFar);
                        rFmt.SetLineAlignment(StringAlignmentCenter);
                        SolidBrush mBr(pal.muted);
                        g.DrawString(FormatColorHex(colVal).c_str(), -1, &smallFont,
                                     RectF(cardX + cardW - 130.0f, (float)rowY, 74.0f, (float)rowH), &rFmt, &mBr);

                        SolidBrush swBr(GdiCol(colVal));
                        Pen swBorder(pal.border, 1.5f);
                        float cy = rowY + (rowH - 24.0f) * 0.5f;
                        g.FillEllipse(&swBr, cardX + cardW - 42.0f, cy, 24.0f, 24.0f);
                        g.DrawEllipse(&swBorder, cardX + cardW - 42.0f, cy, 24.0f, 24.0f);
                        if (rowY >= viewTop && rowY + rowH <= viewBottom) {
                            AddHit(ctx, {(LONG)cardX, (LONG)rowY, (LONG)(cardX + cardW), (LONG)(rowY + rowH)}, hitId);
                        }
                    } else if (sp.kind == RowKind::Choice) {
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY, cardW - 168.0f, (float)rowH), &lFmt, &tBr);
                        RectF pillRc(cardX + cardW - 154.0f, (float)rowY + 9.0f, 138.0f, 28.0f);
                        DrawPillButton(g, smallFont, pillRc, GetChoiceLabel(s, sp.key) + L" \x203A",
                                       pal.track, pal.text, Color(0, 0, 0, 0), 8.0f);
                        if (rowY >= viewTop && rowY + rowH <= viewBottom) {
                            AddHit(ctx, {(LONG)cardX, (LONG)rowY, (LONG)(cardX + cardW), (LONG)(rowY + rowH)}, hitId);
                        }
                    } else if (sp.kind == RowKind::Slider) {
                        int val = GetSliderValue(s, sp.key);
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY + 6.0f, cardW - 104.0f, 22.0f), &lFmt, &tBr);

                        RectF badgeRc(cardX + cardW - 82.0f, (float)rowY + 7.0f, 66.0f, 22.0f);
                        DrawPillButton(g, smallFont, badgeRc, FormatSliderBadge(sp.key, val),
                                       pal.track, accentCol, Color(0, 0, 0, 0), 8.0f);

                        float trX = cardX + 16.0f, trY = (float)rowY + 38.0f, trW = cardW - 32.0f, trH = 5.0f;
                        FillRoundRect(g, RectF(trX, trY, trW, trH), 2.5f, pal.track);
                        float frac = (float)(val - sp.minVal) / (float)std::max(1, sp.maxVal - sp.minVal);
                        frac = std::clamp(frac, 0.0f, 1.0f);
                        FillRoundRect(g, RectF(trX, trY, std::max(5.0f, trW * frac), trH), 2.5f, accentCol);

                        float thumbX = trX + trW * frac - 8.0f;
                        SolidBrush shBr(Color(45, 0, 0, 0));
                        g.FillEllipse(&shBr, thumbX, trY - 4.5f, 16.0f, 16.0f);
                        SolidBrush thumbBr(Color(255, 255, 255, 255));
                        g.FillEllipse(&thumbBr, thumbX, trY - 5.5f, 16.0f, 16.0f);

                        if (rowY >= viewTop && rowY + rowH <= viewBottom) {
                            RECT trRect = {(LONG)trX, (LONG)(rowY + 26), (LONG)(trX + trW), (LONG)(rowY + 54)};
                            AddHit(ctx, trRect, hitId, 0, trRect);
                        }
                    } else if (sp.kind == RowKind::ButtonPair) {
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY, cardW - 186.0f, (float)rowH), &lFmt, &tBr);
                        std::wstring b1 = L"Choose...", b2 = L"Clear";
                        if (sp.key == SK_DEL_RESET_GOAL) { b1 = L"Delete Goal"; b2 = L"Reset Daily"; }
                        else if (sp.key == SK_SYNC_NOW) { b1 = ctx->state->isSyncing ? L"Syncing..." : L"Sync Now"; b2 = ctx->state->syncStatus; }

                        RectF r1(cardX + cardW - 178.0f, (float)rowY + 9.0f, 84.0f, 28.0f);
                        RectF r2(cardX + cardW - 88.0f, (float)rowY + 9.0f, 72.0f, 28.0f);
                        DrawPillButton(g, smallFont, r1, b1,
                                       sp.key == SK_SYNC_NOW ? accentCol : pal.track,
                                       sp.key == SK_SYNC_NOW ? Color(255, 255, 255, 255) : pal.text, Color(0, 0, 0, 0), 8.0f);
                        DrawPillButton(g, smallFont, r2, b2, pal.track,
                                       sp.key == SK_DEL_RESET_GOAL ? Color(255, 255, 69, 58) : pal.muted, Color(0, 0, 0, 0), 8.0f);
                        if (rowY >= viewTop && rowY + rowH <= viewBottom) {
                            AddHit(ctx, {(LONG)r1.X, (LONG)r1.Y, (LONG)(r1.X + r1.Width), (LONG)(r1.Y + r1.Height)}, hitId, 0);
                            if (sp.key != SK_SYNC_NOW) {
                                AddHit(ctx, {(LONG)r2.X, (LONG)r2.Y, (LONG)(r2.X + r2.Width), (LONG)(r2.Y + r2.Height)}, hitId, 1);
                            }
                        }
                    } else if (sp.kind == RowKind::StepInput) {
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY, 160.0f, (float)rowH), &lFmt, &tBr);
                        FillRoundRect(g, RectF(cardX + cardW - 172.0f, (float)rowY + 9.0f, 78.0f, 28.0f), 8.0f, pal.track);
                        RectF appRc(cardX + cardW - 88.0f, (float)rowY + 9.0f, 72.0f, 28.0f);
                        DrawPillButton(g, smallFont, appRc, L"Apply", accentCol, Color(255, 255, 255, 255), Color(0, 0, 0, 0), 8.0f);
                        if (rowY >= viewTop + 4 && rowY + rowH <= viewBottom - 4) {
                            PositionEditIfChanged(ctx->hwnd, ctx->editStep, (int)(cardX + cardW - 166), rowY + 14, 66, 18);
                            showedStep = true;
                            AddHit(ctx, {(LONG)appRc.X, (LONG)appRc.Y, (LONG)(appRc.X + appRc.Width), (LONG)(appRc.Y + appRc.Height)}, hitId, 0);
                        }
                    } else if (sp.kind == RowKind::PathBox) {
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY + 6.0f, 200.0f, 22.0f), &lFmt, &tBr);
                        FillRoundRect(g, RectF(cardX + 16.0f, (float)rowY + 36.0f, cardW - 172.0f, 30.0f), 8.0f, pal.track);
                        RectF b1(cardX + cardW - 148.0f, (float)rowY + 36.0f, 66.0f, 30.0f);
                        RectF b2(cardX + cardW - 76.0f, (float)rowY + 36.0f, 60.0f, 30.0f);
                        DrawPillButton(g, smallFont, b1, L"Browse", pal.track, pal.text, Color(0, 0, 0, 0), 8.0f);
                        DrawPillButton(g, smallFont, b2, L"Open", pal.track, pal.text, Color(0, 0, 0, 0), 8.0f);
                        if (rowY >= viewTop && rowY + rowH <= viewBottom) {
                            PositionEditIfChanged(ctx->hwnd, ctx->editGoalsPath, (int)cardX + 24, rowY + 42, (int)cardW - 188, 18);
                            showedPath = true;
                            AddHit(ctx, {(LONG)b1.X, (LONG)b1.Y, (LONG)(b1.X + b1.Width), (LONG)(b1.Y + b1.Height)}, hitId, 0);
                            AddHit(ctx, {(LONG)b2.X, (LONG)b2.Y, (LONG)(b2.X + b2.Width), (LONG)(b2.Y + b2.Height)}, hitId, 1);
                        }
                    } else if (sp.kind == RowKind::GoalAdder) {
                        g.DrawString(sp.label.c_str(), -1, &bodyFont,
                                     RectF(cardX + 16.0f, (float)rowY + 6.0f, 240.0f, 22.0f), &lFmt, &tBr);
                        FillRoundRect(g, RectF(cardX + 16.0f, (float)rowY + 36.0f, 166.0f, 30.0f), 8.0f, pal.track);
                        FillRoundRect(g, RectF(cardX + 190.0f, (float)rowY + 36.0f, cardW - 284.0f, 30.0f), 8.0f, pal.track);
                        RectF addRc(cardX + cardW - 86.0f, (float)rowY + 36.0f, 70.0f, 30.0f);
                        DrawPillButton(g, smallFont, addRc, L"+ Add", accentCol, Color(255, 255, 255, 255), Color(0, 0, 0, 0), 8.0f);
                        if (rowY >= viewTop && rowY + rowH <= viewBottom) {
                            PositionEditIfChanged(ctx->hwnd, ctx->editGoalName, (int)cardX + 24, rowY + 42, 150, 18);
                            PositionEditIfChanged(ctx->hwnd, ctx->editGoalTarget, (int)cardX + 198, rowY + 42, (int)cardW - 300, 18);
                            showedGoalAdder = true;
                            AddHit(ctx, {(LONG)addRc.X, (LONG)addRc.Y, (LONG)(addRc.X + addRc.Width), (LONG)(addRc.Y + addRc.Height)}, hitId, 0);
                        }
                    }
                }
                rowY += rowH;
            }
            curY += groupH + 6;
            idx = endIdx;
        }

        if (!showedStep) HideEdit(ctx->editStep);
        if (!showedPath) HideEdit(ctx->editGoalsPath);
        if (!showedGoalAdder) { HideEdit(ctx->editGoalName); HideEdit(ctx->editGoalTarget); }

        if (ctx->maxScrollY > 0) {
            float trackH = (float)(viewBottom - viewTop);
            float thumbH = std::max(28.0f, trackH * (trackH / (trackH + ctx->maxScrollY)));
            float thumbY = viewTop + (trackH - thumbH) * ((float)ctx->scrollY / ctx->maxScrollY);
            FillRoundRect(g, RectF((float)(w - 7), thumbY, 3.5f, thumbH), 1.75f, pal.muted);
        }
        g.ResetClip();
    }

    BitBlt(hdc, 0, 0, w, h, memDc, 0, 0, SRCCOPY);
    SelectObject(memDc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDc);
}

static void HandleMainIncrement(MainWndContext* ctx, long long delta) {
    auto& s = ctx->state->settings;
    ULONGLONG now = GetTickCount64();
    if (delta > 0 && s.antiBounce && (now - ctx->state->lastIncrementTick) < (ULONGLONG)s.antiBounceMs) {
        return;
    }
    long long prev = GetCurrentCount(*ctx->state);
    IncrementCurrentCount(*ctx->state, delta);
    long long next = GetCurrentCount(*ctx->state);
    if (delta > 0) {
        ctx->state->lastIncrementTick = now;
        PlayTapFeedback(s, prev, next);
    }
    if (s.clickPulseAnim) {
        ctx->dialPulse = 1.0f;
        SetTimer(ctx->hwnd, IDT_MAIN_PULSE_TIMER, 30, nullptr);
    }
    if (s.mode == CounterMode::Daily) {
        SaveConfig(*ctx->state);
    }
    if (ctx->ballHwndPtr && *ctx->ballHwndPtr) {
        UpdateFloatingBall(*ctx->ballHwndPtr, true);
    }
    InvalidateRect(ctx->hwnd, nullptr, FALSE);
}

static void UpdateSliderFromMouseX(MainWndContext* ctx, int key, const RECT& track, int mouseX) {
    auto specs = GetSettingsForTab(ctx->settingsTab);
    int minV = 0, maxV = 100;
    for (const auto& sp : specs) {
        if (sp.key == key) { minV = sp.minVal; maxV = sp.maxVal; break; }
    }
    double frac = (double)(mouseX - track.left) / (double)std::max(1L, track.right - track.left);
    frac = std::clamp(frac, 0.0, 1.0);
    int newVal = minV + (int)std::round(frac * (maxV - minV));
    SetSliderValue(ctx, key, newVal);
    SaveConfig(*ctx->state);
    if (ctx->ballHwndPtr && *ctx->ballHwndPtr) {
        UpdateFloatingBall(*ctx->ballHwndPtr);
    }
    InvalidateRect(ctx->hwnd, nullptr, FALSE);
}

static void HandleSettingsClick(MainWndContext* ctx, int key, int subAction, const RECT& track, POINT pt) {
    auto& s = ctx->state->settings;

    if (track.right > track.left) {
        ctx->draggingSliderKey = key;
        ctx->draggingSliderTrack = track;
        SetCapture(ctx->hwnd);
        UpdateSliderFromMouseX(ctx, key, track, pt.x);
        return;
    }

    switch (key) {
        case SK_BALL_COLOR:
        case SK_RING_COLOR:
        case SK_GRAD_COLOR:
        case SK_TEXT_COLOR: {
            COLORREF* cp = GetColorPtr(s, key);
            if (cp && PickColor(ctx->hwnd, *cp)) {
                SaveConfig(*ctx->state);
                if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                InvalidateRect(ctx->hwnd, nullptr, FALSE);
            }
            break;
        }
        case SK_RING_STYLE:
            s.ringStyle = (RingStyle)(((int)s.ringStyle + 1) % 5);
            break;
        case SK_TEXT_LAYOUT:
            s.textLayout = (TextLayout)(((int)s.textLayout + 1) % 5);
            break;
        case SK_THEME:
            s.theme = (ThemeMode)(((int)s.theme + 1) % 4);
            ApplyWindowSettings(ctx);
            break;
        case SK_HOTKEY_COMBO:
            if (s.hotkeyVk == VK_SPACE && s.hotkeyModifiers == (MOD_CONTROL | MOD_ALT)) {
                s.hotkeyModifiers = MOD_CONTROL | MOD_SHIFT; s.hotkeyVk = VK_SPACE;
            } else if (s.hotkeyVk == VK_SPACE) {
                s.hotkeyModifiers = 0; s.hotkeyVk = VK_F8;
            } else if (s.hotkeyVk == VK_F8) {
                s.hotkeyModifiers = 0; s.hotkeyVk = VK_F9;
            } else if (s.hotkeyVk == VK_F9) {
                s.hotkeyModifiers = 0; s.hotkeyVk = VK_F10;
            } else {
                s.hotkeyModifiers = MOD_CONTROL | MOD_ALT; s.hotkeyVk = VK_SPACE;
            }
            PostMessageW(ctx->hwnd, WM_APP_RELOAD_HOTKEY, 0, 0);
            break;
        case SK_TAP_SOUND:
            s.tapSound = (SoundMode)(((int)s.tapSound + 1) % 6);
            break;

        case SK_GLASS_EFFECT: s.ballGlassEffect = !s.ballGlassEffect; break;
        case SK_BALL_SHADOW: s.ballShadow = !s.ballShadow; break;
        case SK_INACTIVITY_FADE: s.inactivityFade = !s.inactivityFade; break;
        case SK_CLICK_PULSE: s.clickPulseAnim = !s.clickPulseAnim; break;
        case SK_ANTI_BOUNCE: s.antiBounce = !s.antiBounce; break;
        case SK_BALL_TOPMOST: s.ballAlwaysOnTop = !s.ballAlwaysOnTop; break;
        case SK_MAIN_TOPMOST:
            s.mainAlwaysOnTop = !s.mainAlwaysOnTop;
            ApplyWindowSettings(ctx);
            break;
        case SK_AUTO_FULLSCREEN: s.autoHideFullscreen = !s.autoHideFullscreen; break;
        case SK_SNAP_EDGE: s.snapToEdge = !s.snapToEdge; break;
        case SK_GLOBAL_HOTKEY:
            s.globalHotkeyEnabled = !s.globalHotkeyEnabled;
            PostMessageW(ctx->hwnd, WM_APP_RELOAD_HOTKEY, 0, 0);
            break;
        case SK_MILE_50: s.milestone50 = !s.milestone50; break;
        case SK_MILE_100: s.milestone100 = !s.milestone100; break;
        case SK_GIT_SYNC: s.gitSyncEnabled = !s.gitSyncEnabled; break;
        case SK_LIVE_WATCH: s.liveWatchEnabled = !s.liveWatchEnabled; break;

        case SK_BG_IMAGE:
            if (subAction == 0) {
                std::wstring p = PickFile(ctx->hwnd, L"Images (*.png;*.jpg;*.jpeg;*.bmp)\0*.png;*.jpg;*.jpeg;*.bmp\0All Files\0*.*\0");
                if (!p.empty()) s.bgImagePath = p;
            } else {
                s.bgImagePath.clear();
            }
            break;
        case SK_CUSTOM_TAP_WAV:
            if (subAction == 0) {
                std::wstring p = PickFile(ctx->hwnd, L"WAV Audio (*.wav)\0*.wav\0");
                if (!p.empty()) { s.customTapWav = p; s.tapSound = SoundMode::CustomWav; }
            } else {
                s.customTapWav.clear();
            }
            break;
        case SK_CUSTOM_MILE_WAV:
            if (subAction == 0) {
                std::wstring p = PickFile(ctx->hwnd, L"WAV Audio (*.wav)\0*.wav\0");
                if (!p.empty()) s.customMilestoneWav = p;
            } else {
                s.customMilestoneWav.clear();
            }
            break;
        case SK_STEP_INPUT: {
            BOOL ok = FALSE;
            UINT v = GetDlgItemInt(ctx->hwnd, IDC_EDIT_CUSTOM_STEP, &ok, FALSE);
            if (ok && v >= 1 && v <= 100000) s.stepSize = (int)v;
            break;
        }
        case SK_GOALS_PATH:
            if (subAction == 0) {
                std::wstring p = PickFile(ctx->hwnd, L"Text Files (*.txt)\0*.txt\0All Files\0*.*\0");
                if (!p.empty()) {
                    s.goalsFilePath = p;
                    LoadGoalsFromFile(*ctx->state, false);
                    SetWindowTextW(ctx->editGoalsPath, p.c_str());
                }
            } else {
                ShellExecuteW(ctx->hwnd, L"open", s.goalsFilePath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            break;
        case SK_ADD_GOAL: {
            wchar_t nameBuf[128] = {};
            GetWindowTextW(ctx->editGoalName, nameBuf, 128);
            BOOL ok = FALSE;
            UINT targetVal = GetDlgItemInt(ctx->hwnd, IDC_EDIT_NEW_GOAL_TARGET, &ok, FALSE);
            if (nameBuf[0] != 0 && ok && targetVal > 0) {
                GoalItem g;
                g.name = nameBuf;
                g.count = 0;
                g.target = targetVal;
                g.lineIndex = -1;
                ctx->state->goals.push_back(g);
                s.activeGoalIndex = (int)ctx->state->goals.size() - 1;
                s.mode = CounterMode::Goal;
                SaveGoalsToFile(*ctx->state);
                ctx->state->goalsDirty = true;
                ctx->state->lastModifyTick = GetTickCount64();
                SetWindowTextW(ctx->editGoalName, L"");
            }
            break;
        }
        case SK_DEL_RESET_GOAL:
            if (subAction == 0 && ctx->state->goals.size() > 1) {
                int idx = std::clamp(s.activeGoalIndex, 0, (int)ctx->state->goals.size() - 1);
                int lineIdx = ctx->state->goals[idx].lineIndex;
                ctx->state->goals.erase(ctx->state->goals.begin() + idx);
                if (lineIdx >= 0 && lineIdx < (int)ctx->state->rawTxtLines.size()) {
                    ctx->state->rawTxtLines.erase(ctx->state->rawTxtLines.begin() + lineIdx);
                    for (auto& g : ctx->state->goals) {
                        if (g.lineIndex > lineIdx) g.lineIndex--;
                    }
                }
                s.activeGoalIndex = 0;
                SaveGoalsToFile(*ctx->state);
                ctx->state->goalsDirty = true;
                ctx->state->lastModifyTick = GetTickCount64();
            } else if (subAction == 1) {
                ResetDailyCount(*ctx->state);
            }
            break;
        case SK_SYNC_NOW:
            if (!ctx->state->isSyncing) {
                ctx->state->isSyncing = true;
                ctx->state->syncStatus = L"Syncing...";
                TriggerGitSyncAsync(ctx->hwnd, s.goalsFilePath, true);
            }
            break;
    }

    SaveConfig(*ctx->state);
    if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
    InvalidateRect(ctx->hwnd, nullptr, FALSE);
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = (MainWndContext*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_CREATE: {
            auto* cs = (CREATESTRUCTW*)lParam;
            ctx = (MainWndContext*)cs->lpCreateParams;
            ctx->hwnd = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)ctx);

            ctx->uiFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            ctx->darkEditBrush = CreateSolidBrush(RGB(46, 49, 60));
            ctx->lightEditBrush = CreateSolidBrush(RGB(229, 229, 234));

            HINSTANCE hInst = cs->hInstance;
            auto makeEdit = [&](DWORD extraStyle, const wchar_t* text, int id) {
                HWND h = CreateWindowExW(0, L"EDIT", text, WS_CHILD | ES_AUTOHSCROLL | extraStyle,
                                         0, 0, 100, 18, hwnd, (HMENU)(INT_PTR)id, hInst, nullptr);
                SendMessageW(h, WM_SETFONT, (WPARAM)ctx->uiFont, TRUE);
                return h;
            };
            ctx->editStep = makeEdit(ES_NUMBER, std::to_wstring(ctx->state->settings.stepSize).c_str(), IDC_EDIT_CUSTOM_STEP);
            ctx->editGoalsPath = makeEdit(ES_READONLY, ctx->state->settings.goalsFilePath.c_str(), IDC_EDIT_GOALS_PATH);
            ctx->editGoalName = makeEdit(0, L"", IDC_EDIT_NEW_GOAL_NAME);
            ctx->editGoalTarget = makeEdit(ES_NUMBER, L"260000", IDC_EDIT_NEW_GOAL_TARGET);

            ApplyWindowSettings(ctx);
            SetTimer(hwnd, IDT_SYNC_CHECK_TIMER, 1000, nullptr);
            return 0;
        }

        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            if (!ctx) break;
            HDC hdc = (HDC)wParam;
            ThemePalette pal = GetPalette(ctx->state->settings.theme);
            SetBkColor(hdc, pal.editBgRef);
            SetTextColor(hdc, pal.editTextRef);
            return (LRESULT)(pal.isLight ? ctx->lightEditBrush : ctx->darkEditBrush);
        }

        case WM_PAINT: {
            if (!ctx) break;
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            PaintMainWindow(ctx, hdc, rc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_MOUSEWHEEL: {
            if (ctx && ctx->inSettings && ctx->maxScrollY > 0) {
                int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                ctx->scrollY = std::clamp(ctx->scrollY - (delta / 120) * 36, 0, ctx->maxScrollY);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        }

        case WM_MOUSEMOVE: {
            if (!ctx) break;
            POINT pt = {LOWORD(lParam), HIWORD(lParam)};
            if (ctx->draggingSliderKey != SK_NONE) {
                UpdateSliderFromMouseX(ctx, ctx->draggingSliderKey, ctx->draggingSliderTrack, pt.x);
                return 0;
            }
            int newHover = HIT_NONE, newSub = 0;
            for (const auto& hz : ctx->hitZones) {
                if (PtInRect(&hz.rc, pt)) {
                    newHover = hz.id;
                    newSub = hz.subAction;
                    break;
                }
            }
            if (newHover != ctx->hoverHitId || newSub != ctx->hoverSubAction) {
                ctx->hoverHitId = newHover;
                ctx->hoverSubAction = newSub;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (ctx && ctx->hoverHitId != HIT_NONE) {
                ctx->hoverHitId = HIT_NONE;
                InvalidateRect(ctx->hwnd, nullptr, FALSE);
            }
            return 0;

        case WM_LBUTTONUP:
            if (ctx && ctx->draggingSliderKey != SK_NONE) {
                ctx->draggingSliderKey = SK_NONE;
                if (GetCapture() == hwnd) ReleaseCapture();
                return 0;
            }
            break;

        case WM_LBUTTONDOWN: {
            if (!ctx) break;
            SetFocus(hwnd);
            POINT pt = {LOWORD(lParam), HIWORD(lParam)};
            for (const auto& hz : ctx->hitZones) {
                if (PtInRect(&hz.rc, pt)) {
                    if (hz.id >= HIT_SETTINGS_ROW_BASE) {
                        HandleSettingsClick(ctx, hz.id - HIT_SETTINGS_ROW_BASE, hz.subAction, hz.trackRc, pt);
                        return 0;
                    }
                    switch (hz.id) {
                        case HIT_GEAR:
                            ctx->inSettings = !ctx->inSettings;
                            ctx->scrollY = 0;
                            if (!ctx->inSettings) HideAllEditControls(ctx);
                            SetWindowTextW(ctx->editStep, std::to_wstring(ctx->state->settings.stepSize).c_str());
                            SetWindowTextW(ctx->editGoalsPath, ctx->state->settings.goalsFilePath.c_str());
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        case HIT_TAB_DAILY:
                            ctx->state->settings.mode = CounterMode::Daily;
                            SaveConfig(*ctx->state);
                            if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        case HIT_TAB_GOAL:
                            ctx->state->settings.mode = CounterMode::Goal;
                            SaveConfig(*ctx->state);
                            if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        case HIT_BALL_TOGGLE:
                            PostMessageW(hwnd, WM_APP_TOGGLE_BALL, 0, 0);
                            break;
                        case HIT_BIG_CIRCLE:
                            HandleMainIncrement(ctx, ctx->state->settings.stepSize);
                            break;
                        case HIT_DEC_BTN:
                            HandleMainIncrement(ctx, -ctx->state->settings.stepSize);
                            break;
                        case HIT_RESET_DAILY:
                            ResetDailyCount(*ctx->state);
                            SaveConfig(*ctx->state);
                            if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        case HIT_STEP_1:
                        case HIT_STEP_5:
                        case HIT_STEP_10:
                        case HIT_STEP_50:
                        case HIT_STEP_100: {
                            const int map[] = {1, 5, 10, 50, 100};
                            ctx->state->settings.stepSize = map[hz.id - HIT_STEP_1];
                            SaveConfig(*ctx->state);
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                        }
                        case HIT_GOAL_PREV:
                            if (!ctx->state->goals.empty()) {
                                int n = (int)ctx->state->goals.size();
                                ctx->state->settings.activeGoalIndex = (ctx->state->settings.activeGoalIndex - 1 + n) % n;
                                SaveConfig(*ctx->state);
                                if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                                InvalidateRect(hwnd, nullptr, FALSE);
                            }
                            break;
                        case HIT_GOAL_NEXT:
                            if (!ctx->state->goals.empty()) {
                                int n = (int)ctx->state->goals.size();
                                ctx->state->settings.activeGoalIndex = (ctx->state->settings.activeGoalIndex + 1) % n;
                                SaveConfig(*ctx->state);
                                if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                                InvalidateRect(hwnd, nullptr, FALSE);
                            }
                            break;
                        case HIT_STAB_LOOKS:
                        case HIT_STAB_BEHAVIOR:
                        case HIT_STAB_SOUNDS:
                        case HIT_STAB_STORAGE:
                            ctx->settingsTab = (SettingsTab)(hz.id - HIT_STAB_LOOKS);
                            ctx->scrollY = 0;
                            InvalidateRect(hwnd, nullptr, FALSE);
                            break;
                    }
                    break;
                }
            }
            return 0;
        }

        case WM_RBUTTONDOWN:
            if (ctx && !ctx->inSettings) {
                POINT pt = {LOWORD(lParam), HIWORD(lParam)};
                for (const auto& hz : ctx->hitZones) {
                    if (hz.id == HIT_BIG_CIRCLE && PtInRect(&hz.rc, pt)) {
                        HandleMainIncrement(ctx, -ctx->state->settings.stepSize);
                        return 0;
                    }
                }
            }
            break;

        case WM_KEYDOWN:
            if (ctx && !ctx->inSettings) {
                if (wParam == VK_SPACE || wParam == VK_RETURN) {
                    HandleMainIncrement(ctx, ctx->state->settings.stepSize);
                    return 0;
                }
                if (wParam == VK_BACK || wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT) {
                    HandleMainIncrement(ctx, -ctx->state->settings.stepSize);
                    return 0;
                }
            }
            break;

        case WM_APP_INCREMENT:
            if (ctx) HandleMainIncrement(ctx, ctx->state->settings.stepSize);
            return 0;

        case WM_APP_DECREMENT:
            if (ctx) HandleMainIncrement(ctx, -ctx->state->settings.stepSize);
            return 0;

        case WM_APP_STATE_CHANGED:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;

        case WM_APP_GIT_SYNC_DONE: {
            auto* res = (GitSyncResult*)lParam;
            if (ctx && res) {
                ctx->state->isSyncing = false;
                ctx->state->syncStatus = res->statusText;
                if (res->success) {
                    ctx->state->goalsDirty = false;
                    if (res->fileUpdated) {
                        LoadGoalsFromFile(*ctx->state, false);
                        if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                    }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            delete res;
            return 0;
        }

        case WM_TIMER: {
            if (wParam == IDT_MAIN_PULSE_TIMER && ctx) {
                ctx->dialPulse = std::max(0.0f, ctx->dialPulse - 0.16f);
                if (ctx->dialPulse <= 0.0f) {
                    KillTimer(hwnd, IDT_MAIN_PULSE_TIMER);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == IDT_SYNC_CHECK_TIMER && ctx && ctx->state) {
                auto& st = *ctx->state;
                const auto& s = st.settings;
                ULONGLONG now = GetTickCount64();

                if (CheckExternalGoalsFileChange(st)) {
                    if (ctx->ballHwndPtr && *ctx->ballHwndPtr) UpdateFloatingBall(*ctx->ballHwndPtr);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }

                if (s.gitSyncEnabled && !st.isSyncing) {
                    if (st.goalsDirty && (now - st.lastModifyTick) >= (ULONGLONG)s.gitSyncIntervalSec * 1000ULL) {
                        st.isSyncing = true;
                        st.syncStatus = L"Syncing...";
                        TriggerGitSyncAsync(hwnd, s.goalsFilePath, true);
                        InvalidateRect(hwnd, nullptr, FALSE);
                    } else if (s.liveWatchEnabled && (now - ctx->lastPullTick) >= (ULONGLONG)s.livePullIntervalSec * 1000ULL) {
                        ctx->lastPullTick = now;
                        st.isSyncing = true;
                        TriggerGitSyncAsync(hwnd, s.goalsFilePath, false);
                    }
                }
            }
            return 0;
        }

        case WM_CLOSE:
            ShowWindow(hwnd, SW_HIDE);
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, IDT_SYNC_CHECK_TIMER);
            KillTimer(hwnd, IDT_MAIN_PULSE_TIMER);
            if (ctx) {
                delete ctx->bgImage;
                DeleteObject(ctx->uiFont);
                DeleteObject(ctx->darkEditBrush);
                DeleteObject(ctx->lightEditBrush);
                delete ctx;
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            }
            return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND CreateMainAppWindow(HINSTANCE hInst, AppState* state, HWND* outBallHwnd) {
    const wchar_t* clsName = L"TallyCounterMainWindow";
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = clsName;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = CreateTallyAppIcon(state->settings.ringColor, 32);
    wc.hIconSm = CreateTallyAppIcon(state->settings.ringColor, 16);
    RegisterClassExW(&wc);

    auto* ctx = new MainWndContext();
    ctx->state = state;
    ctx->ballHwndPtr = outBallHwnd;
    ctx->lastPullTick = GetTickCount64();

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = {0, 0, 456, 616};
    AdjustWindowRect(&rc, style, FALSE);
    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;

    int scrW = GetSystemMetrics(SM_CXSCREEN);
    int scrH = GetSystemMetrics(SM_CYSCREEN);

    HWND hwnd = CreateWindowExW(
        0, clsName, L"Tally Counter", style,
        (scrW - winW) / 2, (scrH - winH) / 2, winW, winH,
        nullptr, nullptr, hInst, ctx
    );
    return hwnd;
}

void RefreshMainWindow(HWND mainHwnd) {
    if (IsWindow(mainHwnd)) {
        InvalidateRect(mainHwnd, nullptr, FALSE);
    }
}
