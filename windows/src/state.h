#pragma once

#include <windows.h>
#include <string>
#include <vector>

enum class CounterMode {
    Daily = 0,
    Goal = 1
};

enum class RingStyle {
    Solid = 0,
    Glow = 1,
    Segmented = 2,
    Thin = 3,
    Gradient = 4
};

enum class TextLayout {
    CountAndPctBelow = 0,
    PctAndCountBelow = 1,
    CountOnly = 2,
    PctOnly = 3,
    CountAndMeta = 4
};

enum class ThemeMode {
    Dark = 0,
    Light = 1,
    Midnight = 2,
    Amoled = 3
};

enum class SoundMode {
    Off = 0,
    SoftTick = 1,
    WoodenClick = 2,
    CrystalPop = 3,
    SystemBeep = 4,
    CustomWav = 5
};

struct GoalItem {
    std::wstring name;
    long long count = 0;
    long long target = 1000;
    int lineIndex = -1; // Index in rawTxtLines for comment-preserving updates
};

struct AppSettings {
    // Mode & active goal
    CounterMode mode = CounterMode::Daily;
    int activeGoalIndex = 0;
    long long dailyCount = 0;

    // Step & behavior
    int stepSize = 1;
    bool ballAlwaysOnTop = true;
    bool mainAlwaysOnTop = false;
    bool snapToEdge = false;        // Off by default per spec
    int snapDistance = 16;          // 6..40 px
    bool antiBounce = false;        // Off by default per spec
    int antiBounceMs = 180;         // 50..1000 ms
    bool autoHideFullscreen = true;
    bool clickPulseAnim = true;

    // Floating ball geometry & opacity
    int ballX = 120;
    int ballY = 120;
    int ballSize = 112;             // 52..280 px
    int activeOpacity = 242;        // 40..255
    bool inactivityFade = true;
    int inactiveOpacity = 95;       // 15..255
    int inactivitySeconds = 4;      // 1..60 s
    int fadeSpeedMs = 300;          // 80..1500 ms
    bool ballVisible = true;

    // Looks
    COLORREF ballColor = RGB(26, 30, 42);
    COLORREF ringColor = RGB(76, 175, 255);
    COLORREF gradientEndColor = RGB(167, 139, 250);
    COLORREF textColor = RGB(245, 247, 252);
    RingStyle ringStyle = RingStyle::Glow;
    int ringThickness = 0;          // 0 = auto, or 2..20 px
    TextLayout textLayout = TextLayout::CountAndPctBelow;
    int textScalePct = 100;         // 60..150 %
    bool ballGlassEffect = true;
    bool ballShadow = true;
    ThemeMode theme = ThemeMode::Dark;
    std::wstring bgImagePath;
    int bgDimOpacity = 190;         // 0..245

    // Sounds
    SoundMode tapSound = SoundMode::SoftTick;
    std::wstring customTapWav;
    bool milestone50 = false;
    bool milestone100 = true;
    std::wstring customMilestoneWav;

    // Global hotkey (default Ctrl+Alt+Space)
    bool globalHotkeyEnabled = false;
    UINT hotkeyModifiers = MOD_CONTROL | MOD_ALT;
    UINT hotkeyVk = VK_SPACE;

    // Storage & Git sync
    std::wstring goalsFilePath;
    bool gitSyncEnabled = false;
    int gitSyncIntervalSec = 15;    // 5..300 s
    bool liveWatchEnabled = true;
    int livePullIntervalSec = 30;   // 10..600 s
};

struct AppState {
    AppSettings settings;
    std::vector<GoalItem> goals;
    std::vector<std::wstring> rawTxtLines;
    FILETIME lastTxtWriteTime = {};
    bool goalsDirty = false;
    ULONGLONG lastModifyTick = 0;
    ULONGLONG lastIncrementTick = 0;

    // Sync status for UI display
    std::wstring syncStatus = L"Local";
    bool isSyncing = false;
};

std::wstring GetAppDataDir();
std::wstring GetConfigPath();
std::wstring GetDefaultGoalsPath();

void LoadConfig(AppState& state);
void SaveConfig(const AppState& state);

bool LoadGoalsFromFile(AppState& state, bool forceCreateDefault = true);
bool SaveGoalsToFile(AppState& state);
bool CheckExternalGoalsFileChange(AppState& state);

long long GetCurrentCount(const AppState& state);
long long GetCurrentTarget(const AppState& state);
double GetCurrentProgressRatio(const AppState& state, int& outCycles);
void IncrementCurrentCount(AppState& state, long long delta);
void ResetDailyCount(AppState& state);

std::wstring FormatNumber(long long value);
std::wstring FormatColorHex(COLORREF c);
std::wstring TruncateText(const std::wstring& text, size_t maxChars);
COLORREF GetCycleRingColor(COLORREF baseColor, int cycles);
