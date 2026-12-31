// test_wildcard: 通配规则 + 手动添加归一化（M2 增强）
// 自建两个窗口（自身进程 exe base = test_wildcard）：
//   A) ini 写通配规则键 "test_wild*"（比自身 base 更短的前缀）→ 启动 app →
//      两个窗口都应被加 WS_EX_TOOLWINDOW（证明前缀匹配而非精确匹配）
//   B) --rule "Test_Wild*.Exe"（大小写混合 + .exe 后缀）→ 验证归一化为
//      "test_wild*"（读 ini）且窗口被隐藏
#include <windows.h>
#include <stdio.h>
#include <string>

static bool IsTool(HWND h) { return (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0; }
static void UnTool(HWND h) {
    if (!h || !IsWindow(h)) return;
    SetWindowLongPtrW(h, GWL_EXSTYLE, GetWindowLongPtrW(h, GWL_EXSTYLE) & ~WS_EX_TOOLWINDOW);
}
static void Pump(int ms) {
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < (DWORD)ms) {
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        Sleep(15);
    }
}
static void KillAppAndWait() {
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    for (int i = 0; i < 30 && FindWindowW(L"TaskbarManager_MainWnd", NULL) != NULL; i++)
        Sleep(100);
    Sleep(300);
}
static bool StartApp(const wchar_t* extra) {
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    wchar_t cmd[300];
    swprintf(cmd, 300, L"TaskbarManager.exe %ls", extra);
    if (!CreateProcessW(L"TaskbarManager.exe", cmd, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi))
        return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}
// 轮询等待两个窗口都 toolwindow（最多 6s，泵消息保证跨进程 ShowWindow 可送达）
static bool WaitBothTool(HWND a, HWND b) {
    for (int t = 0; t < 60; t++) {
        Pump(100);
        if (IsTool(a) && IsTool(b)) return true;
    }
    return IsTool(a) && IsTool(b);
}

int main(int argc, char** argv) {
    bool phaseB = argc > 1 && !strcmp(argv[1], "norm");
    wchar_t iniPath[MAX_PATH] = L"";
    {
        // 测试在 tests\ 子目录：ini 以当前目录（工程根，TaskbarManager.exe 所在）为准
        wchar_t full[MAX_PATH] = L"";
        GetCurrentDirectoryW(MAX_PATH, full);
        lstrcpyW(iniPath, full);
        lstrcatW(iniPath, L"\\TaskbarManager.ini");
    }

    KillAppAndWait();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"WildcardTestWnd";
    RegisterClassW(&wc);
    HWND wA = CreateWindowExW(0, L"WildcardTestWnd", L"Alpha-1", WS_OVERLAPPEDWINDOW,
                              100, 100, 300, 200, NULL, NULL, GetModuleHandleW(NULL), NULL);
    HWND wB = CreateWindowExW(0, L"WildcardTestWnd", L"Beta-2", WS_OVERLAPPEDWINDOW,
                              500, 100, 300, 200, NULL, NULL, GetModuleHandleW(NULL), NULL);
    ShowWindow(wA, SW_SHOW);
    ShowWindow(wB, SW_SHOW);
    Pump(300);

    bool ok = false;
    if (!phaseB) {
        // 场景 A：ini 通配规则（前缀比自身 base 短 → 证明是前缀匹配）
        WritePrivateProfileStringW(L"WinRule", L"test_wild*", L"1", iniPath);
        if (!StartApp(L"--background")) { printf("app start failed\n"); return 1; }
        ok = WaitBothTool(wA, wB);
        printf("wildcard ini: A tool=%d B tool=%d (expect 1,1) -> %s\n",
               (int)IsTool(wA), (int)IsTool(wB), ok ? "PASS" : "FAIL");
    } else {
        // 场景 B：--rule 大小写混合 + .exe 后缀 → 归一化为 test_wild*
        if (!StartApp(L"--background --rule Test_Wild*.Exe")) { printf("app start failed\n"); return 1; }
        ok = WaitBothTool(wA, wB);
        wchar_t v[64] = L"";
        GetPrivateProfileStringW(L"WinRule", L"test_wild*", L"", v, 64, iniPath);
        bool norm = wcscmp(v, L"1") == 0;
        printf("wildcard --rule: A tool=%d B tool=%d ini[test_wild*]=%ls -> %s\n",
               (int)IsTool(wA), (int)IsTool(wB), v, (ok && norm) ? "PASS" : "FAIL");
        ok = ok && norm;
    }

    // 清理
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    UnTool(wA);
    UnTool(wB);
    Pump(300);
    DestroyWindow(wA);
    DestroyWindow(wB);
    Pump(200);
    WritePrivateProfileStringW(L"WinRule", NULL, NULL, iniPath);
    WritePrivateProfileStringW(L"WinTitle", NULL, NULL, iniPath);
    HWND t = FindWindowW(L"Shell_TrayWnd", NULL);
    if (t && !IsWindowVisible(t)) ShowWindow(t, SW_SHOW);
    return ok ? 0 : 1;
}
