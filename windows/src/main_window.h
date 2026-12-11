#pragma once

#include <windows.h>
#include "state.h"

HWND CreateMainAppWindow(HINSTANCE hInst, AppState* state, HWND* outBallHwnd);
void RefreshMainWindow(HWND mainHwnd);
