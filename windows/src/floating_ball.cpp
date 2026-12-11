#include "floating_ball.h"
#include "resource.h"
#include "sound.h"
#include <gdiplus.h>
#include <cmath>
#include <algorithm>
#include <vector>

using namespace Gdiplus;

#define IDT_FADE_TIMER   1001
#define IDT_PULSE_TIMER  1002
#define BALL_PAD         14

// Menu command IDs
#define IDM_BALL_DAILY      4001
#define IDM_BALL_GOAL_BASE  4100
#define IDM_BALL_OPEN_APP   4002
#define IDM_BALL_CLOSE      4003

struct BallMenuItemData {
    std::wstring label;
    std::wstring subLabel;
    bool checked = false;
    bool isRed = false;
    bool isSeparator = false;
    bool hasSubmenu = false;
};

struct FloatingBallContext {
    AppState* state = nullptr;
    HWND mainHwnd = nullptr;
    HWND hwnd = nullptr;

    bool draggingMove = false;
    bool draggingResize = false;
    bool mouseMovedEnough = false;
    bool trackingMouseLeave = false;
    bool isHovered = false;
    bool hiddenByFullscreen = false;
    bool menuOpen = false;

    POINT dragStartScreen = {};
    POINT winStartPos = {};
    int startSize = 112;
    int resizeEdgeDirX = 0;
    int resizeEdgeDirY = 0;

    int currentAlpha = 242;
    float pulseAmount = 0.0f;
    ULONGLONG lastInteractTick = 0;
    ULONGLONG lastTopmostCheckTick = 0;

    std::vector<BallMenuItemData*> activeMenuItems;
};

static Color ToGdiColor(COLORREF c, BYTE alpha = 255) {
    return Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

static Color AdjustColor(COLORREF c, int delta, BYTE alpha = 255) {
    int r = std::clamp((int)GetRValue(c) + delta, 0, 255);
    int g = std::clamp((int)GetGValue(c) + delta, 0, 255);
    int b = std::clamp((int)GetBValue(c) + delta, 0, 255);
    return Color(alpha, (BYTE)r, (BYTE)g, (BYTE)b);
}

HICON CreateTallyAppIcon(COLORREF ringColor, int size) {
    Bitmap bmp(size, size, PixelFormat32bppARGB);
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.Clear(Color(0, 0, 0, 0));

    float pad = size * 0.08f;
    float d = size - pad * 2.0f;

    LinearGradientBrush bgBrush(PointF(pad, pad), PointF(pad + d, pad + d),
                                Color(255, 36, 42, 58), Color(255, 16, 20, 28));
    g.FillEllipse(&bgBrush, pad, pad, d, d);

    float penW = std::max(2.0f, size * 0.13f);
    Pen trackPen(Color(60, 255, 255, 255), penW);
    g.DrawEllipse(&trackPen, pad + penW * 0.5f, pad + penW * 0.5f, d - penW, d - penW);

    Pen ringPen(ToGdiColor(ringColor, 255), penW);
    ringPen.SetStartCap(LineCapRound);
    ringPen.SetEndCap(LineCapRound);
    g.DrawArc(&ringPen, pad + penW * 0.5f, pad + penW * 0.5f, d - penW, d - penW, -90.0f, 260.0f);

    SolidBrush dotBrush(Color(245, 245, 247, 250));
    float dotR = size * 0.11f;
    g.FillEllipse(&dotBrush, size * 0.5f - dotR, size * 0.5f - dotR, dotR * 2.0f, dotR * 2.0f);

    HICON hIcon = nullptr;
    bmp.GetHICON(&hIcon);
    return hIcon;
}

static void EnsureBallTopmost(FloatingBallContext* ctx) {
    if (!ctx || !ctx->hwnd || !ctx->state) return;
    const auto& s = ctx->state->settings;
    if (!s.ballAlwaysOnTop || !s.ballVisible || ctx->hiddenByFullscreen || ctx->menuOpen) return;

    // Ensure WS_EX_TOPMOST bit and z-order position are active
    LONG_PTR ex = GetWindowLongPtrW(ctx->hwnd, GWL_EXSTYLE);
    bool needsTopmost = (ex & WS_EX_TOPMOST) == 0;
    if (!needsTopmost) {
        HWND prev = GetWindow(ctx->hwnd, GW_HWNDPREV);
        while (prev) {
            if (IsWindowVisible(prev)) {
                wchar_t cls[32] = {};
                GetClassNameW(prev, cls, 32);
                if (wcscmp(cls, L"#32768") != 0) {
                    needsTopmost = true;
                    break;
                }
            }
            prev = GetWindow(prev, GW_HWNDPREV);
        }
    }
    if (needsTopmost) {
        SetWindowPos(ctx->hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

static bool IsNearBorder(const FloatingBallContext* ctx, int x, int y, int& dirX, int& dirY) {
    int sz = ctx->state->settings.ballSize;
    int winSz = sz + BALL_PAD * 2;
    float cx = winSz * 0.5f;
    float cy = winSz * 0.5f;
    float dx = x - cx;
    float dy = y - cy;
    float dist = std::sqrt(dx * dx + dy * dy);
    float outerR = sz * 0.5f;
    if (dist >= outerR - 8.0f && dist <= outerR + 6.0f) {
        dirX = (std::abs(dx) > outerR * 0.35f) ? (dx > 0 ? 1 : -1) : 0;
        dirY = (std::abs(dy) > outerR * 0.35f) ? (dy > 0 ? 1 : -1) : 0;
        if (dirX == 0 && dirY == 0) dirX = 1;
        return true;
    }
    return false;
}

static void RenderBall(FloatingBallContext* ctx) {
    if (!ctx || !ctx->hwnd || !ctx->state) return;
    const auto& s = ctx->state->settings;
    int sz = s.ballSize;
    int winSz = sz + BALL_PAD * 2;

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = winSz;
    bmi.bmiHeader.biHeight = -winSz;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP hBmp = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = SelectObject(memDc, hBmp);

    if (bits) {
        Graphics g(memDc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(Color(0, 0, 0, 0));

        float margin = (float)BALL_PAD;
        float d = (float)sz;

        int cycles = 0;
        double ratio = GetCurrentProgressRatio(*ctx->state, cycles);
        COLORREF activeRingCol = (s.mode == CounterMode::Daily)
            ? GetCycleRingColor(s.ringColor, cycles)
            : s.ringColor;

        // 1. Soft multi-pass outer shadow
        if (s.ballShadow) {
            for (int i = 4; i >= 1; --i) {
                float expand = i * 2.2f;
                BYTE a = (BYTE)(24 - i * 4);
                SolidBrush sh(Color(a, 0, 0, 0));
                g.FillEllipse(&sh, margin - expand * 0.5f, margin + 2.0f - expand * 0.25f, d + expand, d + expand);
            }
        }

        // 2. Hover / Click pulse halo
        if (ctx->isHovered || ctx->pulseAmount > 0.01f) {
            float haloExpand = 4.0f + ctx->pulseAmount * 7.0f;
            BYTE haloA = (BYTE)std::clamp((int)(ctx->isHovered ? 32 : 0) + (int)(ctx->pulseAmount * 80.0f), 0, 120);
            SolidBrush haloBr(ToGdiColor(activeRingCol, haloA));
            g.FillEllipse(&haloBr, margin - haloExpand * 0.5f, margin - haloExpand * 0.5f, d + haloExpand, d + haloExpand);
        }

        // 3. Ball body with depth gradient
        LinearGradientBrush fillBrush(
            PointF(margin, margin),
            PointF(margin + d, margin + d),
            AdjustColor(s.ballColor, 16, 245),
            AdjustColor(s.ballColor, -14, 248)
        );
        g.FillEllipse(&fillBrush, margin, margin, d, d);

        // 4. Glass sheen & specular rim
        if (s.ballGlassEffect) {
            GraphicsPath clipPath;
            clipPath.AddEllipse(margin + 1.0f, margin + 1.0f, d - 2.0f, d - 2.0f);
            Region oldClip;
            g.GetClip(&oldClip);
            g.SetClip(&clipPath);

            LinearGradientBrush sheen(
                PointF(margin, margin),
                PointF(margin, margin + d * 0.55f),
                Color(44, 255, 255, 255),
                Color(0, 255, 255, 255)
            );
            g.FillEllipse(&sheen, margin + d * 0.08f, margin - d * 0.12f, d * 0.84f, d * 0.65f);
            g.SetClip(&oldClip);

            LinearGradientBrush rimGrad(
                PointF(margin, margin),
                PointF(margin, margin + d),
                Color(75, 255, 255, 255),
                Color(18, 255, 255, 255)
            );
            Pen rimPen(&rimGrad, 1.25f);
            g.DrawEllipse(&rimPen, margin + 0.8f, margin + 0.8f, d - 1.6f, d - 1.6f);
        }

        // 5. Progress ring ("lenta")
        float ringWidth = (s.ringThickness > 0)
            ? (float)s.ringThickness
            : ((s.ringStyle == RingStyle::Thin) ? std::max(2.5f, sz * 0.042f) : std::max(4.5f, sz * 0.078f));
        float inset = margin + ringWidth * 0.5f + 2.5f;
        float rd = (float)sz - (inset - margin) * 2.0f;

        Pen trackPen(Color(42, 255, 255, 255), ringWidth);
        g.DrawEllipse(&trackPen, inset, inset, rd, rd);

        if (ratio > 0.001) {
            float sweep = (float)(ratio * 360.0);
            if (s.ringStyle == RingStyle::Glow || s.ringStyle == RingStyle::Gradient) {
                Pen glowPen(ToGdiColor(activeRingCol, 65), ringWidth * 1.85f);
                glowPen.SetStartCap(LineCapRound);
                glowPen.SetEndCap(LineCapRound);
                g.DrawArc(&glowPen, inset, inset, rd, rd, -90.0f, sweep);
            }

            if (s.ringStyle == RingStyle::Segmented) {
                const int segments = 24;
                float segStep = 360.0f / segments;
                float segSpan = segStep * 0.62f;
                int litCount = (int)std::round(ratio * segments);
                Pen segPen(ToGdiColor(activeRingCol, 255), ringWidth);
                segPen.SetStartCap(LineCapRound);
                segPen.SetEndCap(LineCapRound);
                for (int i = 0; i < litCount; ++i) {
                    g.DrawArc(&segPen, inset, inset, rd, rd, -90.0f + i * segStep, segSpan);
                }
            } else if (s.ringStyle == RingStyle::Gradient) {
                LinearGradientBrush gradBr(
                    PointF(inset, inset),
                    PointF(inset + rd, inset + rd),
                    ToGdiColor(activeRingCol, 255),
                    ToGdiColor(s.gradientEndColor, 255)
                );
                Pen gradPen(&gradBr, ringWidth);
                gradPen.SetStartCap(LineCapRound);
                gradPen.SetEndCap(LineCapRound);
                g.DrawArc(&gradPen, inset, inset, rd, rd, -90.0f, sweep);
            } else {
                Pen ringPen(ToGdiColor(activeRingCol, 255), ringWidth);
                ringPen.SetStartCap(LineCapRound);
                ringPen.SetEndCap(LineCapRound);
                g.DrawArc(&ringPen, inset, inset, rd, rd, -90.0f, sweep);
            }

            // Crisp bright tip indicator on solid/glow/gradient rings
            if (s.ringStyle != RingStyle::Segmented && ratio < 0.995) {
                double rad = (-90.0 + sweep) * 3.141592653589793 / 180.0;
                float cx = inset + rd * 0.5f;
                float cy = inset + rd * 0.5f;
                float tx = cx + (float)(std::cos(rad) * rd * 0.5);
                float ty = cy + (float)(std::sin(rad) * rd * 0.5);
                float tipR = ringWidth * 0.45f;
                SolidBrush tipBr(Color(235, 255, 255, 255));
                g.FillEllipse(&tipBr, tx - tipR, ty - tipR, tipR * 2.0f, tipR * 2.0f);
            }
        }

        // 6. Text
        long long count = GetCurrentCount(*ctx->state);
        int pctInt = (int)std::round(ratio * 100.0);
        std::wstring countStr = FormatNumber(count);
        std::wstring pctStr = std::to_wstring(pctInt) + L"%";
        if (s.mode == CounterMode::Daily && cycles > 0) {
            pctStr += L" \x00B7 x" + std::to_wstring(cycles);
        }

        std::wstring primaryText;
        std::wstring secondaryText;

        switch (s.textLayout) {
            case TextLayout::CountAndPctBelow:
                primaryText = countStr;
                secondaryText = pctStr;
                break;
            case TextLayout::PctAndCountBelow:
                primaryText = pctStr;
                secondaryText = countStr;
                break;
            case TextLayout::CountOnly:
                primaryText = countStr;
                break;
            case TextLayout::PctOnly:
                primaryText = pctStr;
                break;
            case TextLayout::CountAndMeta:
                primaryText = countStr;
                if (s.mode == CounterMode::Daily) {
                    secondaryText = (cycles > 0) ? (L"Cycle " + std::to_wstring(cycles)) : pctStr;
                } else if (!ctx->state->goals.empty()) {
                    int gidx = std::clamp(s.activeGoalIndex, 0, (int)ctx->state->goals.size() - 1);
                    secondaryText = TruncateText(ctx->state->goals[gidx].name, 10);
                }
                break;
        }

        FontFamily ff(L"Segoe UI");
        float scale = s.textScalePct / 100.0f;
        float mainFontSize = std::max(9.0f, sz * (primaryText.size() > 6 ? 0.16f : 0.225f) * scale);
        float subFontSize = std::max(7.5f, sz * 0.115f * scale);

        Font mainFont(&ff, mainFontSize, FontStyleBold, UnitPixel);
        Font subFont(&ff, subFontSize, FontStyleRegular, UnitPixel);

        StringFormat fmt;
        fmt.SetAlignment(StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);

        SolidBrush shadowTxt(Color(95, 0, 0, 0));
        SolidBrush textBrush(ToGdiColor(s.textColor, 255));
        SolidBrush subBrush(ToGdiColor(s.textColor, 185));

        if (secondaryText.empty()) {
            RectF rc(inset + 4.0f, inset + 4.0f, rd - 8.0f, rd - 8.0f);
            RectF rcSh = rc; rcSh.Y += 1.0f;
            g.DrawString(primaryText.c_str(), -1, &mainFont, rcSh, &fmt, &shadowTxt);
            g.DrawString(primaryText.c_str(), -1, &mainFont, rc, &fmt, &textBrush);
        } else {
            RectF rcTop(inset + 4.0f, margin + sz * 0.26f, rd - 8.0f, sz * 0.30f);
            RectF rcTopSh = rcTop; rcTopSh.Y += 1.0f;
            RectF rcBot(inset + 4.0f, margin + sz * 0.56f, rd - 8.0f, sz * 0.22f);
            g.DrawString(primaryText.c_str(), -1, &mainFont, rcTopSh, &fmt, &shadowTxt);
            g.DrawString(primaryText.c_str(), -1, &mainFont, rcTop, &fmt, &textBrush);
            g.DrawString(secondaryText.c_str(), -1, &subFont, rcBot, &fmt, &subBrush);
        }
    }

    POINT ptSrc = {0, 0};
    SIZE wndSize = {winSz, winSz};
    BLENDFUNCTION bf = {};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = (BYTE)std::clamp(ctx->currentAlpha, 12, 255);
    bf.AlphaFormat = AC_SRC_ALPHA;

    UpdateLayeredWindow(ctx->hwnd, screenDc, nullptr, &wndSize, memDc, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(memDc, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
}

static void SnapPositionToWorkArea(FloatingBallContext* ctx, int& x, int& y) {
    int sz = ctx->state->settings.ballSize;
    int winSz = sz + BALL_PAD * 2;
    POINT pt = {x + winSz / 2, y + winSz / 2};
    HMONITOR hMon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        RECT wa = mi.rcWork;
        int snapDist = ctx->state->settings.snapDistance;
        // Align visible ball edge (offset by BALL_PAD) to work area
        if (std::abs((x + BALL_PAD) - wa.left) < snapDist) x = wa.left - BALL_PAD;
        if (std::abs((x + BALL_PAD + sz) - wa.right) < snapDist) x = wa.right - sz - BALL_PAD;
        if (std::abs((y + BALL_PAD) - wa.top) < snapDist) y = wa.top - BALL_PAD;
        if (std::abs((y + BALL_PAD + sz) - wa.bottom) < snapDist) y = wa.bottom - sz - BALL_PAD;
    }
}

static void FreeMenuItems(FloatingBallContext* ctx) {
    for (auto* p : ctx->activeMenuItems) delete p;
    ctx->activeMenuItems.clear();
}

static void ShowBallContextMenu(FloatingBallContext* ctx, POINT screenPt) {
    FreeMenuItems(ctx);
    const auto& s = ctx->state->settings;
    const auto& goals = ctx->state->goals;

    HMENU hMenu = CreatePopupMenu();
    HMENU hGoalSub = nullptr;

    auto addOwnerItem = [&](HMENU menu, UINT id, const std::wstring& label, const std::wstring& subLabel,
                            bool checked, bool isRed, bool isSep, HMENU subMenu = nullptr) {
        auto* data = new BallMenuItemData{label, subLabel, checked, isRed, isSep, subMenu != nullptr};
        ctx->activeMenuItems.push_back(data);

        MENUITEMINFOW mii = {};
        mii.cbSize = sizeof(mii);
        mii.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_ID | (subMenu ? MIIM_SUBMENU : 0);
        mii.fType = MFT_OWNERDRAW | (isSep ? MFT_SEPARATOR : 0);
        mii.wID = id;
        mii.hSubMenu = subMenu;
        mii.dwItemData = (ULONG_PTR)data;
        InsertMenuItemW(menu, GetMenuItemCount(menu), TRUE, &mii);
    };

    addOwnerItem(hMenu, IDM_BALL_DAILY, L"Daily", L"", s.mode == CounterMode::Daily, false, false);

    std::wstring activeGoalSub;
    if (s.mode == CounterMode::Goal && !goals.empty()) {
        int gidx = std::clamp(s.activeGoalIndex, 0, (int)goals.size() - 1);
        activeGoalSub = TruncateText(goals[gidx].name, 16);
    }

    if (goals.size() <= 1) {
        addOwnerItem(hMenu, IDM_BALL_GOAL_BASE, L"Goals", activeGoalSub, s.mode == CounterMode::Goal, false, false);
    } else {
        hGoalSub = CreatePopupMenu();
        for (size_t i = 0; i < goals.size(); ++i) {
            bool isChecked = (s.mode == CounterMode::Goal && s.activeGoalIndex == (int)i);
            std::wstring sub = FormatNumber(goals[i].count) + L"/" + FormatNumber(goals[i].target);
            addOwnerItem(hGoalSub, IDM_BALL_GOAL_BASE + (UINT)i, TruncateText(goals[i].name, 20), sub, isChecked, false, false);
        }
        addOwnerItem(hMenu, 0, L"Goals", activeGoalSub, s.mode == CounterMode::Goal, false, false, hGoalSub);
    }

    addOwnerItem(hMenu, 0, L"", L"", false, false, true);
    addOwnerItem(hMenu, IDM_BALL_OPEN_APP, L"Open the app", L"", false, false, false);
    addOwnerItem(hMenu, IDM_BALL_CLOSE, L"Close", L"", false, true, false);

    ctx->menuOpen = true;
    SetForegroundWindow(ctx->hwnd);
    UINT cmd = TrackPopupMenuEx(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                                screenPt.x, screenPt.y, ctx->hwnd, nullptr);
    ctx->menuOpen = false;

    if (cmd == IDM_BALL_DAILY) {
        ctx->state->settings.mode = CounterMode::Daily;
        SaveConfig(*ctx->state);
        UpdateFloatingBall(ctx->hwnd);
        PostMessageW(ctx->mainHwnd, WM_APP_STATE_CHANGED, 0, 0);
    } else if (cmd >= IDM_BALL_GOAL_BASE && cmd < IDM_BALL_GOAL_BASE + 500) {
        int idx = (int)(cmd - IDM_BALL_GOAL_BASE);
        if (idx >= 0 && idx < (int)ctx->state->goals.size()) {
            ctx->state->settings.mode = CounterMode::Goal;
            ctx->state->settings.activeGoalIndex = idx;
            SaveConfig(*ctx->state);
            UpdateFloatingBall(ctx->hwnd);
            PostMessageW(ctx->mainHwnd, WM_APP_STATE_CHANGED, 0, 0);
        }
    } else if (cmd == IDM_BALL_OPEN_APP) {
        PostMessageW(ctx->mainHwnd, WM_APP_OPEN_MAIN, 0, 0);
    } else if (cmd == IDM_BALL_CLOSE) {
        ctx->state->settings.ballVisible = false;
        SaveConfig(*ctx->state);
        SetFloatingBallVisible(ctx->hwnd, false);
        PostMessageW(ctx->mainHwnd, WM_APP_STATE_CHANGED, 0, 0);
    }

    DestroyMenu(hMenu);
    FreeMenuItems(ctx);
    EnsureBallTopmost(ctx);
}

static LRESULT CALLBACK BallWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* ctx = (FloatingBallContext*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_CREATE: {
            auto* cs = (CREATESTRUCTW*)lParam;
            ctx = (FloatingBallContext*)cs->lpCreateParams;
            ctx->hwnd = hwnd;
            ctx->lastInteractTick = GetTickCount64();
            ctx->currentAlpha = ctx->state->settings.activeOpacity;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)ctx);
            SetTimer(hwnd, IDT_FADE_TIMER, 60, nullptr);
            RenderBall(ctx);
            return 0;
        }

        case WM_WINDOWPOSCHANGING: {
            if (ctx && ctx->state && ctx->state->settings.ballAlwaysOnTop &&
                ctx->state->settings.ballVisible && !ctx->hiddenByFullscreen && !ctx->menuOpen) {
                auto* wp = (WINDOWPOS*)lParam;
                if ((wp->flags & SWP_NOZORDER) == 0) {
                    wp->hwndInsertAfter = HWND_TOPMOST;
                }
            }
            break;
        }

        case WM_MEASUREITEM: {
            auto* mis = (MEASUREITEMSTRUCT*)lParam;
            if (mis->CtlType == ODT_MENU && mis->itemData) {
                auto* data = (BallMenuItemData*)mis->itemData;
                if (data->isSeparator) {
                    mis->itemWidth = 150;
                    mis->itemHeight = 8;
                } else {
                    mis->itemWidth = data->subLabel.empty() ? 165 : 225;
                    mis->itemHeight = 30;
                }
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            auto* dis = (DRAWITEMSTRUCT*)lParam;
            if (dis->CtlType == ODT_MENU && dis->itemData) {
                auto* data = (BallMenuItemData*)dis->itemData;
                HDC hdc = dis->hDC;
                RECT rc = dis->rcItem;
                bool selected = (dis->itemState & ODS_SELECTED) != 0;

                HBRUSH bgBrush = CreateSolidBrush(selected ? RGB(48, 55, 72) : RGB(24, 28, 38));
                FillRect(hdc, &rc, bgBrush);
                DeleteObject(bgBrush);

                if (data->isSeparator) {
                    int midY = (rc.top + rc.bottom) / 2;
                    HPEN pen = CreatePen(PS_SOLID, 1, RGB(58, 64, 82));
                    HGDIOBJ oldPen = SelectObject(hdc, pen);
                    MoveToEx(hdc, rc.left + 10, midY, nullptr);
                    LineTo(hdc, rc.right - 10, midY);
                    SelectObject(hdc, oldPen);
                    DeleteObject(pen);
                    return TRUE;
                }

                SetBkMode(hdc, TRANSPARENT);
                HFONT hFont = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                          CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
                HFONT hSmall = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
                HGDIOBJ oldFont = SelectObject(hdc, hFont);

                SetTextColor(hdc, data->isRed ? RGB(248, 113, 113) : RGB(240, 243, 248));
                RECT rcLabel = {rc.left + 12, rc.top, rc.right - 34, rc.bottom};
                DrawTextW(hdc, data->label.c_str(), -1, &rcLabel, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

                if (!data->subLabel.empty()) {
                    SIZE szLabel = {};
                    GetTextExtentPoint32W(hdc, data->label.c_str(), (int)data->label.size(), &szLabel);
                    SelectObject(hdc, hSmall);
                    SetTextColor(hdc, RGB(145, 153, 170));
                    RECT rcSub = {rc.left + 18 + szLabel.cx, rc.top + 1, rc.right - 32, rc.bottom};
                    DrawTextW(hdc, data->subLabel.c_str(), -1, &rcSub, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    SelectObject(hdc, hFont);
                }

                if (data->checked) {
                    SetTextColor(hdc, RGB(96, 185, 255));
                    RECT rcTick = {rc.right - 28, rc.top, rc.right - 10, rc.bottom};
                    DrawTextW(hdc, L"\x2713", -1, &rcTick, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                }

                SelectObject(hdc, oldFont);
                DeleteObject(hFont);
                DeleteObject(hSmall);
                return TRUE;
            }
            break;
        }

        case WM_SETCURSOR: {
            if (!ctx) break;
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            int dx = 0, dy = 0;
            if (IsNearBorder(ctx, pt.x, pt.y, dx, dy)) {
                LPCWSTR cur = IDC_SIZEWE;
                if ((dx > 0 && dy > 0) || (dx < 0 && dy < 0)) cur = IDC_SIZENWSE;
                else if ((dx > 0 && dy < 0) || (dx < 0 && dy > 0)) cur = IDC_SIZENESW;
                else if (dx == 0 && dy != 0) cur = IDC_SIZENS;
                SetCursor(LoadCursorW(nullptr, cur));
                return TRUE;
            }
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }

        case WM_LBUTTONDOWN: {
            if (!ctx) break;
            ctx->lastInteractTick = GetTickCount64();
            ctx->isHovered = true;
            SetCapture(hwnd);
            GetCursorPos(&ctx->dragStartScreen);
            RECT rc;
            GetWindowRect(hwnd, &rc);
            ctx->winStartPos = {rc.left, rc.top};
            ctx->startSize = ctx->state->settings.ballSize;
            ctx->mouseMovedEnough = false;

            POINT clientPt = {LOWORD(lParam), HIWORD(lParam)};
            if (IsNearBorder(ctx, clientPt.x, clientPt.y, ctx->resizeEdgeDirX, ctx->resizeEdgeDirY)) {
                ctx->draggingResize = true;
                ctx->draggingMove = false;
            } else {
                ctx->draggingMove = true;
                ctx->draggingResize = false;
            }
            return 0;
        }

        case WM_MOUSEMOVE: {
            if (!ctx) break;
            ctx->lastInteractTick = GetTickCount64();
            if (!ctx->isHovered) {
                ctx->isHovered = true;
                RenderBall(ctx);
            }
            if (!ctx->trackingMouseLeave) {
                TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                ctx->trackingMouseLeave = true;
            }

            if (ctx->draggingMove || ctx->draggingResize) {
                POINT cur;
                GetCursorPos(&cur);
                int dx = cur.x - ctx->dragStartScreen.x;
                int dy = cur.y - ctx->dragStartScreen.y;
                if (std::abs(dx) > 4 || std::abs(dy) > 4) {
                    ctx->mouseMovedEnough = true;
                }

                HWND zAfter = ctx->state->settings.ballAlwaysOnTop ? HWND_TOPMOST : HWND_TOP;
                if (ctx->draggingMove && ctx->mouseMovedEnough) {
                    int nx = ctx->winStartPos.x + dx;
                    int ny = ctx->winStartPos.y + dy;
                    if (ctx->state->settings.snapToEdge) {
                        SnapPositionToWorkArea(ctx, nx, ny);
                    }
                    SetWindowPos(hwnd, zAfter, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
                } else if (ctx->draggingResize && ctx->mouseMovedEnough) {
                    int delta = (ctx->resizeEdgeDirX != 0) ? dx * ctx->resizeEdgeDirX : dy * ctx->resizeEdgeDirY;
                    int newSize = std::clamp(ctx->startSize + delta, 52, 280);
                    if (newSize != ctx->state->settings.ballSize) {
                        ctx->state->settings.ballSize = newSize;
                        int winSz = newSize + BALL_PAD * 2;
                        SetWindowPos(hwnd, zAfter, 0, 0, winSz, winSz, SWP_NOMOVE | SWP_NOACTIVATE);
                        RenderBall(ctx);
                    }
                }
            }
            return 0;
        }

        case WM_MOUSELEAVE: {
            if (ctx) {
                ctx->trackingMouseLeave = false;
                ctx->isHovered = false;
                ctx->lastInteractTick = GetTickCount64();
                RenderBall(ctx);
            }
            return 0;
        }

        case WM_LBUTTONUP: {
            if (!ctx) break;
            if (GetCapture() == hwnd) ReleaseCapture();

            if (ctx->draggingMove && !ctx->mouseMovedEnough) {
                PostMessageW(ctx->mainHwnd, WM_APP_INCREMENT, 0, 0);
            } else if (ctx->draggingMove || ctx->draggingResize) {
                RECT rc;
                GetWindowRect(hwnd, &rc);
                ctx->state->settings.ballX = rc.left;
                ctx->state->settings.ballY = rc.top;
                SaveConfig(*ctx->state);
                PostMessageW(ctx->mainHwnd, WM_APP_STATE_CHANGED, 0, 0);
            }
            ctx->draggingMove = false;
            ctx->draggingResize = false;
            EnsureBallTopmost(ctx);
            return 0;
        }

        case WM_MBUTTONDOWN: {
            if (!ctx) break;
            ctx->lastInteractTick = GetTickCount64();
            PostMessageW(ctx->mainHwnd, WM_APP_DECREMENT, 0, 0);
            return 0;
        }

        case WM_RBUTTONUP: {
            if (!ctx) break;
            ctx->lastInteractTick = GetTickCount64();
            POINT pt;
            GetCursorPos(&pt);
            ShowBallContextMenu(ctx, pt);
            return 0;
        }

        case WM_TIMER: {
            if (wParam == IDT_FADE_TIMER && ctx && ctx->state) {
                const auto& s = ctx->state->settings;
                ULONGLONG now = GetTickCount64();

                // Periodic z-order lock every ~500ms
                if (now - ctx->lastTopmostCheckTick >= 500) {
                    ctx->lastTopmostCheckTick = now;
                    EnsureBallTopmost(ctx);
                }

                int targetAlpha = s.activeOpacity;
                if (s.inactivityFade && !ctx->isHovered && !ctx->draggingMove && !ctx->draggingResize) {
                    ULONGLONG elapsed = now - ctx->lastInteractTick;
                    if (elapsed >= (ULONGLONG)s.inactivitySeconds * 1000ULL) {
                        targetAlpha = s.inactiveOpacity;
                    }
                }

                bool needRedraw = false;
                if (ctx->currentAlpha != targetAlpha) {
                    int ticks = std::max(1, s.fadeSpeedMs / 60);
                    int stepSize = std::max(4, std::abs(s.activeOpacity - s.inactiveOpacity) / ticks);
                    int diff = targetAlpha - ctx->currentAlpha;
                    ctx->currentAlpha += (std::abs(diff) <= stepSize) ? diff : (diff > 0 ? stepSize : -stepSize);
                    needRedraw = true;
                }

                if (ctx->pulseAmount > 0.0f) {
                    ctx->pulseAmount = std::max(0.0f, ctx->pulseAmount - 0.18f);
                    needRedraw = true;
                }

                if (needRedraw) {
                    RenderBall(ctx);
                }
            }
            return 0;
        }

        case WM_DESTROY: {
            KillTimer(hwnd, IDT_FADE_TIMER);
            if (ctx) {
                FreeMenuItems(ctx);
                delete ctx;
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND CreateFloatingBallWindow(HINSTANCE hInst, HWND mainHwnd, AppState* state) {
    const wchar_t* clsName = L"TallyCounterFloatingBall";
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = BallWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = clsName;
    wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
    RegisterClassExW(&wc);

    auto* ctx = new FloatingBallContext();
    ctx->state = state;
    ctx->mainHwnd = mainHwnd;

    int winSz = state->settings.ballSize + BALL_PAD * 2;
    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
    if (state->settings.ballAlwaysOnTop) exStyle |= WS_EX_TOPMOST;

    HWND hwnd = CreateWindowExW(
        exStyle,
        clsName,
        L"Tally Ball",
        WS_POPUP,
        state->settings.ballX, state->settings.ballY, winSz, winSz,
        nullptr, nullptr, hInst, ctx
    );

    if (hwnd && state->settings.ballVisible) {
        SetWindowPos(hwnd, state->settings.ballAlwaysOnTop ? HWND_TOPMOST : HWND_TOP,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    return hwnd;
}

void TriggerBallPulse(HWND ballHwnd) {
    if (!IsWindow(ballHwnd)) return;
    auto* ctx = (FloatingBallContext*)GetWindowLongPtrW(ballHwnd, GWLP_USERDATA);
    if (ctx && ctx->state->settings.clickPulseAnim) {
        ctx->pulseAmount = 1.0f;
        RenderBall(ctx);
    }
}

void UpdateFloatingBall(HWND ballHwnd, bool triggerPulse) {
    if (!IsWindow(ballHwnd)) return;
    auto* ctx = (FloatingBallContext*)GetWindowLongPtrW(ballHwnd, GWLP_USERDATA);
    if (ctx) {
        int winSz = ctx->state->settings.ballSize + BALL_PAD * 2;
        RECT rc;
        GetWindowRect(ballHwnd, &rc);
        HWND zAfter = ctx->state->settings.ballAlwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
        if ((rc.right - rc.left) != winSz) {
            SetWindowPos(ballHwnd, zAfter, 0, 0, winSz, winSz, SWP_NOMOVE | SWP_NOACTIVATE);
        } else {
            SetWindowPos(ballHwnd, zAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        ctx->currentAlpha = ctx->state->settings.activeOpacity;
        ctx->lastInteractTick = GetTickCount64();
        if (triggerPulse && ctx->state->settings.clickPulseAnim) {
            ctx->pulseAmount = 1.0f;
        }
        RenderBall(ctx);
    }
}

void SetFloatingBallVisible(HWND ballHwnd, bool visible, bool hiddenByFullscreen) {
    if (!IsWindow(ballHwnd)) return;
    auto* ctx = (FloatingBallContext*)GetWindowLongPtrW(ballHwnd, GWLP_USERDATA);
    if (ctx) {
        ctx->hiddenByFullscreen = hiddenByFullscreen;
    }
    if (visible) {
        HWND zAfter = (ctx && ctx->state->settings.ballAlwaysOnTop) ? HWND_TOPMOST : HWND_TOP;
        SetWindowPos(ballHwnd, zAfter, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(ballHwnd, SW_HIDE);
    }
}
