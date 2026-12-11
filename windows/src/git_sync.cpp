#include "git_sync.h"
#include <thread>
#include <atomic>
#include <shlwapi.h>

static std::atomic<bool> g_syncInProgress{false};

std::wstring FindGitRepoRoot(const std::wstring& filePath) {
    if (filePath.empty()) return L"";
    wchar_t dir[MAX_PATH] = {};
    wcsncpy_s(dir, filePath.c_str(), MAX_PATH - 1);

    DWORD pathAttrs = GetFileAttributesW(dir);
    if (pathAttrs == INVALID_FILE_ATTRIBUTES || !(pathAttrs & FILE_ATTRIBUTE_DIRECTORY)) {
        PathRemoveFileSpecW(dir);
    }

    while (dir[0] != 0) {
        std::wstring gitDir = std::wstring(dir) + L"\\.git";
        DWORD attrs = GetFileAttributesW(gitDir.c_str());
        // A worktree or submodule stores its .git metadata as a file, not a directory.
        if (attrs != INVALID_FILE_ATTRIBUTES) {
            return std::wstring(dir);
        }
        if (!PathRemoveFileSpecW(dir)) break;
    }
    return L"";
}

static bool RunGitCommand(const std::wstring& workDir, const std::wstring& args, DWORD& outExitCode) {
    std::wstring cmdLine = L"git " + args;
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    PROCESS_INFORMATION pi = {};
    // CreateProcessW requires mutable command line buffer
    std::wstring mutableCmd = cmdLine;
    BOOL ok = CreateProcessW(
        nullptr,
        &mutableCmd[0],
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        workDir.c_str(),
        &si,
        &pi
    );

    if (!ok) {
        outExitCode = 1;
        return false;
    }

    WaitForSingleObject(pi.hProcess, 25000);
    GetExitCodeProcess(pi.hProcess, &outExitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

void TriggerGitSyncAsync(HWND notifyHwnd, const std::wstring& filePath, bool pushChanges) {
    bool expected = false;
    if (!g_syncInProgress.compare_exchange_strong(expected, true)) {
        return;
    }

    std::thread([notifyHwnd, filePath, pushChanges]() {
        auto* res = new GitSyncResult();
        std::wstring repoRoot = FindGitRepoRoot(filePath);
        if (repoRoot.empty()) {
            res->success = false;
            res->statusText = L"No .git repo found";
            g_syncInProgress = false;
            if (IsWindow(notifyHwnd)) {
                PostMessageW(notifyHwnd, WM_APP_GIT_SYNC_DONE, 0, (LPARAM)res);
            } else {
                delete res;
            }
            return;
        }

        // Compute relative path if inside repo
        std::wstring relPath = filePath;
        if (filePath.size() > repoRoot.size() + 1 &&
            _wcsnicmp(filePath.c_str(), repoRoot.c_str(), repoRoot.size()) == 0) {
            relPath = filePath.substr(repoRoot.size() + 1);
        }

        DWORD exitCode = 0;
        if (pushChanges) {
            RunGitCommand(repoRoot, L"add \"" + relPath + L"\"", exitCode);
            // Commit may return 1 if nothing to commit, which is fine
            RunGitCommand(repoRoot, L"commit -m \"Update tally\"", exitCode);
        }

        // Pull with rebase & autostash so remote edits merge cleanly
        bool pullStarted = RunGitCommand(repoRoot, L"pull --rebase --autostash", exitCode);
        if (!pullStarted || exitCode != 0) {
            res->success = false;
            res->statusText = L"Git pull failed";
            g_syncInProgress = false;
            if (IsWindow(notifyHwnd)) {
                PostMessageW(notifyHwnd, WM_APP_GIT_SYNC_DONE, 0, (LPARAM)res);
            } else {
                delete res;
            }
            return;
        }

        if (pushChanges) {
            bool pushStarted = RunGitCommand(repoRoot, L"-c push.default=upstream push", exitCode);
            if (!pushStarted || exitCode != 0) {
                res->success = false;
                res->statusText = L"Git push failed";
                g_syncInProgress = false;
                if (IsWindow(notifyHwnd)) {
                    PostMessageW(notifyHwnd, WM_APP_GIT_SYNC_DONE, 0, (LPARAM)res);
                } else {
                    delete res;
                }
                return;
            }
        }

        res->success = true;
        res->fileUpdated = true;
        res->statusText = pushChanges ? L"Synced" : L"Pulled";
        g_syncInProgress = false;
        if (IsWindow(notifyHwnd)) {
            PostMessageW(notifyHwnd, WM_APP_GIT_SYNC_DONE, 0, (LPARAM)res);
        } else {
            delete res;
        }
    }).detach();
}
