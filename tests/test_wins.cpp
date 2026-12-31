// test_wins: 窗口隐藏规则闭环（M2）
// 开 notepad → 启动 app --win-test（加规则 2 秒后移除）→ 轮询验证：
// 规则生效期 notepad 顶层窗口带 WS_EX_TOOLWINDOW（任务栏按钮随之消失），
// 规则移除后样式还原（窗口本体全程可见）。
#include <windows.h>
#include <string.h>
#include <string>
#include <stdio.h>

// 规则 ini 必须用绝对路径：WritePrivateProfileString 对相对路径按系统目录解析（会失败）
static std::wstring IniAbs() {
    wchar_t full[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, full, MAX_PATH);
    wchar_t* slash = wcsrchr(full, L'\\');
    if (slash) slash[1] = 0;
    return std::wstring(full) + L"TaskbarManager.ini";
}

static BOOL CALLBACK FindNotepad(HWND h, LPARAM lp) {
    auto* out = (HWND*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (!pid) return TRUE;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return TRUE;
    wchar_t path[MAX_PATH] = L"";
    DWORD sz = MAX_PATH;
    BOOL has = QueryFullProcessImageNameW(p, 0, path, &sz);
    CloseHandle(p);
    if (has && wcsstr(path, L"notepad.exe") && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)
        && !(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) // 排除 notepad 自带的辅助工具窗
        *out = h;
    return TRUE;
}
static HWND NotepadWnd() {
    HWND h = NULL;
    EnumWindows(FindNotepad, (LPARAM)&h);
    return h;
}
static bool StartApp(const wchar_t* args) {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    wchar_t cmd[256];
    swprintf(cmd, 256, L"TaskbarManager.exe %ls", args); // 宽 printf 必须用 %ls（%s 按窄字符串解释）
    if (!CreateProcessW(L"TaskbarManager.exe", cmd, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi))
        return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}
static bool PollTool(HWND np, bool want, int ms) {
    for (int t = 0; t < ms / 100; t++) {
        if (!IsWindow(np)) return false;
        bool tool = !!(GetWindowLongPtrW(np, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
        if (tool == want) return true;
        Sleep(100);
    }
    return false;
}
// Phase 2（hook）: app --rule notepad 常驻 → 新开的 notepad 窗口被自动应用
static int HookPhase() {
    // 确保没有旧实例：单实例互斥下，旧实例未退净会让新实例直接退出
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    for (int i = 0; i < 30 && FindWindowW(L"TaskbarManager_MainWnd", NULL) != NULL; i++)
        Sleep(100);
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    if (!StartApp(L"--background --rule notepad")) { printf("app start failed\n"); return 1; }
    Sleep(2500);
    if (!FindWindowW(L"TaskbarManager_MainWnd", NULL)) { printf("[dbg] app instance not alive\n"); return 1; }
    // 新开一个 notepad 窗口（WinEventHook 应自动应用规则）
    wchar_t cmd[] = L"notepad.exe";
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("notepad start failed: %lu\n", GetLastError()); return 1;
    }
    DWORD npPid = pi.dwProcessId;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    // 按类名捕获主窗口（钩子应用后它带工具窗样式，不能用"排除工具窗"的选择器）
    HWND np = NULL;
    for (int t = 0; t < 50 && !np; t++) {
        HWND w = NULL;
        while ((w = FindWindowExW(NULL, w, L"Notepad", NULL)) != NULL)
            if (IsWindowVisible(w) && !GetWindow(w, GW_OWNER)) np = w;
        if (!np) Sleep(100);
    }
    if (!np) {
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, npPid);
        DWORD code = 0;
        if (p) { GetExitCodeProcess(p, &code); CloseHandle(p); }
        printf("[dbg] main window not found in 5s, pid %lu alive=%d exit=%lu\n", npPid, p != NULL, code);
    }
    bool ok = np && PollTool(np, true, 4000);
    // 应用规则的闪隐重建会让可见性短暂为 false，等它稳定（窗口应重新可见）
    for (int t = 0; ok && t < 20 && !IsWindowVisible(np); t++) Sleep(50);
    ok = ok && np && IsWindowVisible(np);
    printf("hook phase: pid=%lu window=%p auto_applied=%d visible_kept=%d -> %s\n",
           npPid, np, (int)(np && !!(GetWindowLongPtrW(np, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)),
           (int)(np && IsWindowVisible(np)), ok ? "PASS" : "FAIL");
    // 清理：杀 app（模拟崩溃）→ 手动还原样式 → 清 ini
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    if (np) {
        LONG_PTR ex = GetWindowLongPtrW(np, GWL_EXSTYLE);
        SetWindowLongPtrW(np, GWL_EXSTYLE, ex & ~WS_EX_TOOLWINDOW);
        // 闪隐一次让任务栏按钮回来
        ShowWindow(np, SW_HIDE);
        ShowWindow(np, SW_SHOWNA);
    }
    system("taskkill /f /im notepad.exe >nul 2>&1");
    Sleep(500);
    WritePrivateProfileStringW(L"WinRule", NULL, NULL, IniAbs().c_str());
    HWND t = FindWindowW(L"Shell_TrayWnd", NULL);
    if (t && !IsWindowVisible(t)) ShowWindow(t, SW_SHOW);
    return ok ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "hook")) return HookPhase();
    // 确保没有旧实例：单实例互斥下，旧实例未退净会让新实例直接退出
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    for (int i = 0; i < 30 && FindWindowW(L"TaskbarManager_MainWnd", NULL) != NULL; i++)
        Sleep(100);
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    wchar_t cmd[] = L"notepad.exe";
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        printf("notepad start failed\n");
        return 1;
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    // notepad 窗口就绪重试（间歇性 1.5s 不够：进程被杀后重启有延迟）
    HWND np = NULL;
    for (int t = 0; t < 20 && !np; t++) {
        Sleep(300);
        np = NotepadWnd();
    }
    if (!np) { printf("no notepad window\n"); return 1; }
    printf("notepad hwnd=%p tool_before=%d (expect 0)\n", np,
           (int)(!!(GetWindowLongPtrW(np, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)));

    // 启动 app 自测：加规则 2 秒后移除
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    wchar_t cmd2[] = L"TaskbarManager.exe --win-test";
    if (!CreateProcessW(L"TaskbarManager.exe", cmd2, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi)) {
        printf("app start failed\n");
        system("taskkill /f /im notepad.exe >nul 2>&1");
        return 1;
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);

    // 轮询 4 秒：观察 TOOLWINDOW 加上 → 移除
    bool seenTool = false, seenClear = false;
    bool visibleDuring = true;
    for (int t = 0; t < 40; t++) {
        if (!IsWindow(np)) { printf("notepad window gone (unexpected)\n"); break; }
        bool tool = !!(GetWindowLongPtrW(np, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
        if (tool && !seenTool) printf("t=%.1fs toolwindow ON\n", t * 0.1);
        if (tool) seenTool = true;
        if (seenTool && !tool && !seenClear) { printf("t=%.1fs toolwindow OFF\n", t * 0.1); }
        if (seenTool && !tool) seenClear = true;
        if (seenTool && !seenClear && !IsWindowVisible(np)) visibleDuring = false;
        if (seenClear) break;
        Sleep(100);
    }
    // 兜底：万一 app 异常，手动清样式还原
    if (seenTool && !seenClear) {
        printf("[!] rule not removed, force restore\n");
        LONG_PTR ex = GetWindowLongPtrW(np, GWL_EXSTYLE);
        SetWindowLongPtrW(np, GWL_EXSTYLE, ex & ~WS_EX_TOOLWINDOW);
    }
    bool finalOk = !(GetWindowLongPtrW(np, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
    printf("result: tool_appeared=%d tool_cleared=%d visible_kept=%d final_clean=%d -> %s\n",
           (int)seenTool, (int)seenClear, (int)visibleDuring, (int)finalOk,
           (seenTool && seenClear && visibleDuring && finalOk) ? "PASS" : "FAIL");

    // 清理
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    system("taskkill /f /im notepad.exe >nul 2>&1");
    Sleep(500);
    // 还原任务栏与 ini 兜底
    HWND t = FindWindowW(L"Shell_TrayWnd", NULL);
    if (t && !IsWindowVisible(t)) ShowWindow(t, SW_SHOW);
    WritePrivateProfileStringW(L"WinRule", NULL, NULL, IniAbs().c_str());
    return 0;
}
