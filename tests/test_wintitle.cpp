// test_wintitle: 标题过滤闭环（M2 增强）
// 测试程序自建两个顶层窗口（标题 "Alpha-1" / "Beta-2"），设规则：本 exe 的
// 标题含 "Alpha" 的窗口才隐藏；启动 app（从 ini 读规则）→ 验证只有 Alpha
// 窗口被加 WS_EX_TOOLWINDOW，Beta 保持原样。
#include <windows.h>
#include <stdio.h>
#include <string>

static bool IsTool(HWND h) { return (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0; }
static void Pump(int ms) {
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < (DWORD)ms) {
        MSG m;
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        Sleep(15);
    }
}
static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(h, msg, wp, lp);
}
int main(int argc, char** argv) {
    bool wild = (argc > 1 && std::string(argv[1]) == "wild");   // wild：标题通配（Alpha*1 命中 Alpha-1）
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    // 等旧实例真正退出（单实例互斥下，未退净会让新实例走"第二实例"路径直接退出）
    for (int i = 0; i < 30 && FindWindowW(L"TaskbarManager_MainWnd", NULL) != NULL; i++)
        Sleep(100);
    Sleep(300);
    // 自身 exe base 名
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(NULL, path, MAX_PATH);
    std::wstring full = path;
    size_t slash = full.find_last_of(L"\\/");
    std::wstring base = full.substr(slash + 1);
    size_t dot = base.find_last_of(L'.');
    if (dot != std::wstring::npos) base = base.substr(0, dot);
    printf("exe base=%ls\n", base.c_str());

    WNDCLASSW wc = {};
    wc.lpfnWndProc = Proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"TitleFilterTestWnd";
    RegisterClassW(&wc);
    HWND wA = CreateWindowExW(0, L"TitleFilterTestWnd", L"Alpha-1", WS_OVERLAPPEDWINDOW,
                              100, 100, 300, 200, NULL, NULL, GetModuleHandleW(NULL), NULL);
    HWND wB = CreateWindowExW(0, L"TitleFilterTestWnd", L"Beta-2", WS_OVERLAPPEDWINDOW,
                              500, 100, 300, 200, NULL, NULL, GetModuleHandleW(NULL), NULL);
    ShowWindow(wA, SW_SHOW);
    ShowWindow(wB, SW_SHOW);

    // ini 路径必须用绝对路径：WritePrivateProfileString 对相对路径会按系统目录解析
    wchar_t iniPath[MAX_PATH] = L"";
    {
        // 测试在 tests\ 子目录：ini 以当前目录（工程根，TaskbarManager.exe 所在）为准
        wchar_t full[MAX_PATH] = L"";
        GetCurrentDirectoryW(MAX_PATH, full);
        wcscpy_s(iniPath, full);
        wcscat_s(iniPath, L"\\TaskbarManager.ini");
    }
    WritePrivateProfileStringW(L"WinRule", base.c_str(), L"1", iniPath);
    WritePrivateProfileStringW(L"WinTitle", base.c_str(), wild ? L"Alpha*1" : L"Alpha", iniPath);

    // 启动 app（后台，从 ini 读规则）
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    wchar_t args[] = L"TaskbarManager.exe --background";
    CreateProcessW(L"TaskbarManager.exe", args, NULL, NULL, FALSE, 0, NULL, cwd, &si, &pi);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);

    // 轮询最多 6 秒：app 启动 + WinsStartup 应用规则需要时间
    bool aTool = false, bTool = false;
    for (int t = 0; t < 60; t++) {
        Pump(100);
        if (IsWindow(wA) && IsTool(wA)) break; // 观察到 Alpha 被隐藏（轮询保持消息泵）
    }
    aTool = IsTool(wA);
    bTool = IsTool(wB);
    bool ok = aTool && !bTool;
    printf("filter=%ls | Alpha window tool=%d (expect 1) | Beta window tool=%d (expect 0) -> %s\n",
           wild ? L"Alpha*1" : L"Alpha", (int)aTool, (int)bTool, ok ? "PASS" : "FAIL");

    // 清理
    system("taskkill /f /im TaskbarManager.exe >nul 2>&1");
    if (wA && IsWindow(wA)) {
        SetWindowLongPtrW(wA, GWL_EXSTYLE, GetWindowLongPtrW(wA, GWL_EXSTYLE) & ~WS_EX_TOOLWINDOW);
    }
    DestroyWindow(wA);
    DestroyWindow(wB);
    Pump(200);
    WritePrivateProfileStringW(L"WinRule", NULL, NULL, iniPath);
    WritePrivateProfileStringW(L"WinTitle", NULL, NULL, iniPath);
    HWND t = FindWindowW(L"Shell_TrayWnd", NULL);
    if (t && !IsWindowVisible(t)) ShowWindow(t, SW_SHOW);
    return ok ? 0 : 1;
}
