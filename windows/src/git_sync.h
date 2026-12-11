#pragma once

#include <windows.h>
#include <string>

#define WM_APP_GIT_SYNC_DONE (WM_APP + 101)

struct GitSyncResult {
    bool success = false;
    bool fileUpdated = false;
    std::wstring statusText;
};

std::wstring FindGitRepoRoot(const std::wstring& filePath);
void TriggerGitSyncAsync(HWND notifyHwnd, const std::wstring& filePath, bool pushChanges);
