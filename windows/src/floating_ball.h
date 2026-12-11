#pragma once

#include <windows.h>
#include "state.h"

HWND CreateFloatingBallWindow(HINSTANCE hInst, HWND mainHwnd, AppState* state);
void UpdateFloatingBall(HWND ballHwnd, bool triggerPulse = false);
void SetFloatingBallVisible(HWND ballHwnd, bool visible, bool hiddenByFullscreen = false);
void TriggerBallPulse(HWND ballHwnd);
HICON CreateTallyAppIcon(COLORREF ringColor, int size = 32);
