#include "state.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <cstdio>

static std::wstring Trim(const std::wstring& s) {
    size_t start = s.find_first_not_of(L" \t\r\n");
    if (start == std::wstring::npos) return L"";
    size_t end = s.find_last_not_of(L" \t\r\n");
    return s.substr(start, end - start + 1);
}

static std::wstring Utf8ToWide(const std::string& str) {
    if (str.empty()) return L"";
    int needed = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), nullptr, 0);
    std::wstring res(needed, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), &res[0], needed);
    return res;
}

static std::string WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int needed = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    std::string res(needed, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), &res[0], needed, nullptr, nullptr);
    return res;
}

static bool ParseNumberWithCommas(const std::wstring& s, long long& out) {
    std::wstring clean;
    clean.reserve(s.size());
    for (wchar_t ch : s) {
        if (ch >= L'0' && ch <= L'9') {
            clean.push_back(ch);
        } else if (ch == L'-' && clean.empty()) {
            clean.push_back(ch);
        } else if (ch == L',' || ch == L'_' || ch == L' ') {
            continue;
        } else {
            return false;
        }
    }
    if (clean.empty() || clean == L"-") return false;
    try {
        out = std::stoll(clean);
        return true;
    } catch (...) {
        return false;
    }
}

std::wstring GetAppDataDir() {
    wchar_t path[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, path))) {
        std::wstring dir = std::wstring(path) + L"\\TallyCounter";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir;
    }
    return L".";
}

std::wstring GetConfigPath() {
    return GetAppDataDir() + L"\\config.ini";
}

std::wstring GetDefaultGoalsPath() {
    return GetAppDataDir() + L"\\goals.txt";
}

static int ReadIniInt(const std::wstring& ini, const wchar_t* key, int def) {
    return (int)GetPrivateProfileIntW(L"Settings", key, def, ini.c_str());
}

static long long ReadIniLL(const std::wstring& ini, const wchar_t* key, long long def) {
    wchar_t buf[64] = {};
    GetPrivateProfileStringW(L"Settings", key, L"", buf, 64, ini.c_str());
    if (buf[0] == 0) return def;
    long long v = def;
    if (ParseNumberWithCommas(buf, v)) return v;
    return def;
}

static std::wstring ReadIniStr(const std::wstring& ini, const wchar_t* key, const std::wstring& def) {
    wchar_t buf[MAX_PATH] = {};
    GetPrivateProfileStringW(L"Settings", key, def.c_str(), buf, MAX_PATH, ini.c_str());
    return buf;
}

static void WriteIniInt(const std::wstring& ini, const wchar_t* key, int val) {
    WritePrivateProfileStringW(L"Settings", key, std::to_wstring(val).c_str(), ini.c_str());
}

static void WriteIniLL(const std::wstring& ini, const wchar_t* key, long long val) {
    WritePrivateProfileStringW(L"Settings", key, std::to_wstring(val).c_str(), ini.c_str());
}

static void WriteIniStr(const std::wstring& ini, const wchar_t* key, const std::wstring& val) {
    WritePrivateProfileStringW(L"Settings", key, val.c_str(), ini.c_str());
}

void LoadConfig(AppState& state) {
    std::wstring ini = GetConfigPath();
    auto& s = state.settings;

    s.mode = (CounterMode)std::clamp(ReadIniInt(ini, L"Mode", 0), 0, 1);
    s.activeGoalIndex = std::max(0, ReadIniInt(ini, L"ActiveGoalIndex", 0));
    s.dailyCount = std::max(0LL, ReadIniLL(ini, L"DailyCount", 0));

    s.stepSize = std::clamp(ReadIniInt(ini, L"StepSize", 1), 1, 100000);
    s.ballAlwaysOnTop = ReadIniInt(ini, L"BallAlwaysOnTop", 1) != 0;
    s.mainAlwaysOnTop = ReadIniInt(ini, L"MainAlwaysOnTop", 0) != 0;
    s.snapToEdge = ReadIniInt(ini, L"SnapToEdge", 0) != 0;
    s.snapDistance = std::clamp(ReadIniInt(ini, L"SnapDistance", 16), 6, 40);
    s.antiBounce = ReadIniInt(ini, L"AntiBounce", 0) != 0;
    s.antiBounceMs = std::clamp(ReadIniInt(ini, L"AntiBounceMs", 180), 50, 1000);
    s.autoHideFullscreen = ReadIniInt(ini, L"AutoHideFullscreen", 1) != 0;
    s.clickPulseAnim = ReadIniInt(ini, L"ClickPulseAnim", 1) != 0;

    s.ballX = ReadIniInt(ini, L"BallX", 120);
    s.ballY = ReadIniInt(ini, L"BallY", 120);
    s.ballSize = std::clamp(ReadIniInt(ini, L"BallSize", 112), 52, 280);
    s.activeOpacity = std::clamp(ReadIniInt(ini, L"ActiveOpacity", 242), 40, 255);
    s.inactivityFade = ReadIniInt(ini, L"InactivityFade", 1) != 0;
    s.inactiveOpacity = std::clamp(ReadIniInt(ini, L"InactiveOpacity", 95), 15, 255);
    s.inactivitySeconds = std::clamp(ReadIniInt(ini, L"InactivitySeconds", 4), 1, 60);
    s.fadeSpeedMs = std::clamp(ReadIniInt(ini, L"FadeSpeedMs", 300), 80, 1500);
    s.ballVisible = ReadIniInt(ini, L"BallVisible", 1) != 0;

    s.ballColor = (COLORREF)ReadIniInt(ini, L"BallColor", (int)RGB(26, 30, 42));
    s.ringColor = (COLORREF)ReadIniInt(ini, L"RingColor", (int)RGB(76, 175, 255));
    s.gradientEndColor = (COLORREF)ReadIniInt(ini, L"GradientEndColor", (int)RGB(167, 139, 250));
    s.textColor = (COLORREF)ReadIniInt(ini, L"TextColor", (int)RGB(245, 247, 252));
    s.ringStyle = (RingStyle)std::clamp(ReadIniInt(ini, L"RingStyle", 1), 0, 4);
    s.ringThickness = std::clamp(ReadIniInt(ini, L"RingThickness", 0), 0, 20);
    s.textLayout = (TextLayout)std::clamp(ReadIniInt(ini, L"TextLayout", 0), 0, 4);
    s.textScalePct = std::clamp(ReadIniInt(ini, L"TextScalePct", 100), 60, 150);
    s.ballGlassEffect = ReadIniInt(ini, L"BallGlassEffect", 1) != 0;
    s.ballShadow = ReadIniInt(ini, L"BallShadow", 1) != 0;
    s.theme = (ThemeMode)std::clamp(ReadIniInt(ini, L"Theme", 0), 0, 3);
    s.bgImagePath = ReadIniStr(ini, L"BgImagePath", L"");
    s.bgDimOpacity = std::clamp(ReadIniInt(ini, L"BgDimOpacity", 190), 0, 245);

    s.tapSound = (SoundMode)std::clamp(ReadIniInt(ini, L"TapSound", 1), 0, 5);
    s.customTapWav = ReadIniStr(ini, L"CustomTapWav", L"");
    s.milestone50 = ReadIniInt(ini, L"Milestone50", 0) != 0;
    s.milestone100 = ReadIniInt(ini, L"Milestone100", 1) != 0;
    s.customMilestoneWav = ReadIniStr(ini, L"CustomMilestoneWav", L"");

    s.globalHotkeyEnabled = ReadIniInt(ini, L"GlobalHotkeyEnabled", 0) != 0;
    s.hotkeyModifiers = (UINT)ReadIniInt(ini, L"HotkeyModifiers", (int)(MOD_CONTROL | MOD_ALT));
    s.hotkeyVk = (UINT)ReadIniInt(ini, L"HotkeyVk", (int)VK_SPACE);

    s.goalsFilePath = ReadIniStr(ini, L"GoalsFilePath", GetDefaultGoalsPath());
    if (s.goalsFilePath.empty()) s.goalsFilePath = GetDefaultGoalsPath();
    s.gitSyncEnabled = ReadIniInt(ini, L"GitSyncEnabled", 0) != 0;
    s.gitSyncIntervalSec = std::clamp(ReadIniInt(ini, L"GitSyncIntervalSec", 15), 5, 300);
    s.liveWatchEnabled = ReadIniInt(ini, L"LiveWatchEnabled", 1) != 0;
    s.livePullIntervalSec = std::clamp(ReadIniInt(ini, L"LivePullIntervalSec", 30), 10, 600);
}

void SaveConfig(const AppState& state) {
    std::wstring ini = GetConfigPath();
    const auto& s = state.settings;

    WriteIniInt(ini, L"Mode", (int)s.mode);
    WriteIniInt(ini, L"ActiveGoalIndex", s.activeGoalIndex);
    WriteIniLL(ini, L"DailyCount", s.dailyCount);

    WriteIniInt(ini, L"StepSize", s.stepSize);
    WriteIniInt(ini, L"BallAlwaysOnTop", s.ballAlwaysOnTop ? 1 : 0);
    WriteIniInt(ini, L"MainAlwaysOnTop", s.mainAlwaysOnTop ? 1 : 0);
    WriteIniInt(ini, L"SnapToEdge", s.snapToEdge ? 1 : 0);
    WriteIniInt(ini, L"SnapDistance", s.snapDistance);
    WriteIniInt(ini, L"AntiBounce", s.antiBounce ? 1 : 0);
    WriteIniInt(ini, L"AntiBounceMs", s.antiBounceMs);
    WriteIniInt(ini, L"AutoHideFullscreen", s.autoHideFullscreen ? 1 : 0);
    WriteIniInt(ini, L"ClickPulseAnim", s.clickPulseAnim ? 1 : 0);

    WriteIniInt(ini, L"BallX", s.ballX);
    WriteIniInt(ini, L"BallY", s.ballY);
    WriteIniInt(ini, L"BallSize", s.ballSize);
    WriteIniInt(ini, L"ActiveOpacity", s.activeOpacity);
    WriteIniInt(ini, L"InactivityFade", s.inactivityFade ? 1 : 0);
    WriteIniInt(ini, L"InactiveOpacity", s.inactiveOpacity);
    WriteIniInt(ini, L"InactivitySeconds", s.inactivitySeconds);
    WriteIniInt(ini, L"FadeSpeedMs", s.fadeSpeedMs);
    WriteIniInt(ini, L"BallVisible", s.ballVisible ? 1 : 0);

    WriteIniInt(ini, L"BallColor", (int)s.ballColor);
    WriteIniInt(ini, L"RingColor", (int)s.ringColor);
    WriteIniInt(ini, L"GradientEndColor", (int)s.gradientEndColor);
    WriteIniInt(ini, L"TextColor", (int)s.textColor);
    WriteIniInt(ini, L"RingStyle", (int)s.ringStyle);
    WriteIniInt(ini, L"RingThickness", s.ringThickness);
    WriteIniInt(ini, L"TextLayout", (int)s.textLayout);
    WriteIniInt(ini, L"TextScalePct", s.textScalePct);
    WriteIniInt(ini, L"BallGlassEffect", s.ballGlassEffect ? 1 : 0);
    WriteIniInt(ini, L"BallShadow", s.ballShadow ? 1 : 0);
    WriteIniInt(ini, L"Theme", (int)s.theme);
    WriteIniStr(ini, L"BgImagePath", s.bgImagePath);
    WriteIniInt(ini, L"BgDimOpacity", s.bgDimOpacity);

    WriteIniInt(ini, L"TapSound", (int)s.tapSound);
    WriteIniStr(ini, L"CustomTapWav", s.customTapWav);
    WriteIniInt(ini, L"Milestone50", s.milestone50 ? 1 : 0);
    WriteIniInt(ini, L"Milestone100", s.milestone100 ? 1 : 0);
    WriteIniStr(ini, L"CustomMilestoneWav", s.customMilestoneWav);

    WriteIniInt(ini, L"GlobalHotkeyEnabled", s.globalHotkeyEnabled ? 1 : 0);
    WriteIniInt(ini, L"HotkeyModifiers", (int)s.hotkeyModifiers);
    WriteIniInt(ini, L"HotkeyVk", (int)s.hotkeyVk);

    WriteIniStr(ini, L"GoalsFilePath", s.goalsFilePath);
    WriteIniInt(ini, L"GitSyncEnabled", s.gitSyncEnabled ? 1 : 0);
    WriteIniInt(ini, L"GitSyncIntervalSec", s.gitSyncIntervalSec);
    WriteIniInt(ini, L"LiveWatchEnabled", s.liveWatchEnabled ? 1 : 0);
    WriteIniInt(ini, L"LivePullIntervalSec", s.livePullIntervalSec);
}

static FILETIME GetFileModTime(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA fad = {};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fad)) {
        return fad.ftLastWriteTime;
    }
    return {};
}

bool LoadGoalsFromFile(AppState& state, bool forceCreateDefault) {
    const std::wstring& path = state.settings.goalsFilePath;
    if (path.empty()) return false;

    DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        if (!forceCreateDefault) return false;
        std::ofstream out(WideToUtf8(path), std::ios::binary);
        if (out.is_open()) {
            out << "# Tally Counter Goals\n";
            out << "// Format: <Goal Name> : <Goal Count>/<Goal>\n";
            out << "Main Goal : 0/260000\n";
            out << "Long Term : 0/520000\n";
            out.close();
        }
    }

    std::ifstream in(WideToUtf8(path), std::ios::binary);
    if (!in.is_open()) return false;

    std::vector<std::wstring> lines;
    std::vector<GoalItem> parsedGoals;
    std::string lineUtf8;
    int idx = 0;

    while (std::getline(in, lineUtf8)) {
        if (!lineUtf8.empty() && lineUtf8.back() == '\r') {
            lineUtf8.pop_back();
        }
        std::wstring line = Utf8ToWide(lineUtf8);
        if (idx == 0 && !line.empty() && line[0] == 0xFEFF) {
            line.erase(0, 1);
        }
        lines.push_back(line);

        std::wstring trimmed = Trim(line);
        if (!trimmed.empty() && trimmed[0] != L'#' &&
            !(trimmed.size() >= 2 && trimmed[0] == L'/' && trimmed[1] == L'/')) {
            size_t colonPos = trimmed.find(L':');
            if (colonPos != std::wstring::npos) {
                std::wstring name = Trim(trimmed.substr(0, colonPos));
                std::wstring rest = Trim(trimmed.substr(colonPos + 1));
                size_t slashPos = rest.find(L'/');
                if (slashPos != std::wstring::npos && !name.empty()) {
                    std::wstring countStr = Trim(rest.substr(0, slashPos));
                    std::wstring targetStr = Trim(rest.substr(slashPos + 1));
                    long long countVal = 0, targetVal = 0;
                    if (ParseNumberWithCommas(countStr, countVal) &&
                        ParseNumberWithCommas(targetStr, targetVal) && targetVal > 0) {
                        GoalItem item;
                        item.name = name;
                        item.count = std::max(0LL, countVal);
                        item.target = targetVal;
                        item.lineIndex = idx;
                        parsedGoals.push_back(item);
                    }
                }
            }
        }
        idx++;
    }

    state.rawTxtLines = std::move(lines);
    state.goals = std::move(parsedGoals);
    if (state.goals.empty()) {
        GoalItem def;
        def.name = L"Main Goal";
        def.count = 0;
        def.target = 260000;
        def.lineIndex = -1;
        state.goals.push_back(def);
    }
    if (state.settings.activeGoalIndex >= (int)state.goals.size()) {
        state.settings.activeGoalIndex = 0;
    }
    state.lastTxtWriteTime = GetFileModTime(path);
    return true;
}

bool SaveGoalsToFile(AppState& state) {
    const std::wstring& path = state.settings.goalsFilePath;
    if (path.empty()) return false;

    std::vector<std::wstring> outLines = state.rawTxtLines;
    for (auto& g : state.goals) {
        std::wstring formatted = g.name + L" : " + std::to_wstring(g.count) + L"/" + std::to_wstring(g.target);
        if (g.lineIndex >= 0 && g.lineIndex < (int)outLines.size()) {
            outLines[g.lineIndex] = formatted;
        } else {
            g.lineIndex = (int)outLines.size();
            outLines.push_back(formatted);
        }
    }
    state.rawTxtLines = outLines;

    std::ofstream out(WideToUtf8(path), std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    for (size_t i = 0; i < outLines.size(); ++i) {
        out << WideToUtf8(outLines[i]);
        if (i + 1 < outLines.size()) out << "\n";
    }
    out << "\n";
    out.close();

    state.lastTxtWriteTime = GetFileModTime(path);
    return true;
}

bool CheckExternalGoalsFileChange(AppState& state) {
    if (!state.settings.liveWatchEnabled || state.settings.goalsFilePath.empty()) return false;
    FILETIME ft = GetFileModTime(state.settings.goalsFilePath);
    if (ft.dwLowDateTime == 0 && ft.dwHighDateTime == 0) return false;
    if (CompareFileTime(&ft, &state.lastTxtWriteTime) != 0) {
        return LoadGoalsFromFile(state, false);
    }
    return false;
}

long long GetCurrentCount(const AppState& state) {
    if (state.settings.mode == CounterMode::Daily) {
        return state.settings.dailyCount;
    }
    if (state.goals.empty()) return 0;
    int idx = std::clamp(state.settings.activeGoalIndex, 0, (int)state.goals.size() - 1);
    return state.goals[idx].count;
}

long long GetCurrentTarget(const AppState& state) {
    if (state.settings.mode == CounterMode::Daily) {
        return 100;
    }
    if (state.goals.empty()) return 100;
    int idx = std::clamp(state.settings.activeGoalIndex, 0, (int)state.goals.size() - 1);
    return std::max(1LL, state.goals[idx].target);
}

double GetCurrentProgressRatio(const AppState& state, int& outCycles) {
    long long count = GetCurrentCount(state);
    if (state.settings.mode == CounterMode::Daily) {
        outCycles = (int)(count / 100);
        if (count == 0) return 0.0;
        long long rem = count % 100;
        if (rem == 0) return 1.0;
        return (double)rem / 100.0;
    } else {
        outCycles = 0;
        long long target = GetCurrentTarget(state);
        return std::clamp((double)count / (double)target, 0.0, 1.0);
    }
}

void IncrementCurrentCount(AppState& state, long long delta) {
    if (state.settings.mode == CounterMode::Daily) {
        state.settings.dailyCount = std::max(0LL, state.settings.dailyCount + delta);
    } else if (!state.goals.empty()) {
        int idx = std::clamp(state.settings.activeGoalIndex, 0, (int)state.goals.size() - 1);
        state.goals[idx].count = std::max(0LL, state.goals[idx].count + delta);
        SaveGoalsToFile(state);
        state.goalsDirty = true;
        state.lastModifyTick = GetTickCount64();
    }
}

void ResetDailyCount(AppState& state) {
    state.settings.dailyCount = 0;
}

std::wstring FormatNumber(long long value) {
    bool neg = value < 0;
    std::wstring digits = std::to_wstring(neg ? -value : value);
    std::wstring res;
    int count = 0;
    for (int i = (int)digits.size() - 1; i >= 0; --i) {
        if (count > 0 && count % 3 == 0) {
            res.push_back(L',');
        }
        res.push_back(digits[i]);
        count++;
    }
    if (neg) res.push_back(L'-');
    std::reverse(res.begin(), res.end());
    return res;
}

std::wstring FormatColorHex(COLORREF c) {
    wchar_t buf[16] = {};
    swprintf_s(buf, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
    return buf;
}

std::wstring TruncateText(const std::wstring& text, size_t maxChars) {
    if (text.size() <= maxChars) return text;
    if (maxChars <= 3) return text.substr(0, maxChars);
    return text.substr(0, maxChars - 3) + L"...";
}

COLORREF GetCycleRingColor(COLORREF baseColor, int cycles) {
    if (cycles <= 0) return baseColor;
    static const COLORREF kPalette[] = {
        RGB(76, 175, 255),
        RGB(52, 211, 153),
        RGB(251, 191, 36),
        RGB(244, 114, 182),
        RGB(167, 139, 250),
        RGB(248, 113, 113),
        RGB(45, 212, 191)
    };
    return kPalette[cycles % (sizeof(kPalette) / sizeof(kPalette[0]))];
}
